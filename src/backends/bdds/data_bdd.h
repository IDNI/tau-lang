// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// data_bdd.h - A small BDD with a node budget, and bit-level circuits on it

#ifndef __IDNI__TAU__BACKENDS__BDDS__DATA_BDD_H__
#define __IDNI__TAU__BACKENDS__BDDS__DATA_BDD_H__

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "global_limits.h"
#include "union_find.h"

namespace idni::tau_lang {

// A reduced ordered BDD without complement edges; node 0 is false and node 1
// true. A table grown past `max_nodes` live nodes sets `full`, and every
// result from then on is meaningless: the caller must check `full` and give
// up, or collect() and redo the work. Once full, the operations return at
// once, and remember nothing. A memo of the operations grown to `max_memo`
// entries (0 for no bound) sets `full` too under memo_policy::give_up, and
// is emptied under memo_policy::clear, which costs recomputation only.
//
// collect() frees the nodes no root reaches and reuses their ids, so an id a
// root reaches never changes; any other id held across it is dangling.
//
// With a deadline (stop_at), the table counts as full from the moment it
// passes, `late` says so, and no collection clears it.
struct data_bdd {
	// A node id, an index into `nodes`.
	using id = uint32_t;
	// The ids of the false and true leaves.
	static constexpr id F = 0, T = 1;
	// The variable of a leaf, and the op of an empty memo slot.
	static constexpr uint32_t leaf = UINT32_MAX;
	// the variable of a freed node
	static constexpr uint32_t freed = UINT32_MAX - 1;
	// A decision node: `var` ? hi : lo.
	struct nd { uint32_t var; id lo, hi; };
	// An operation's arguments and result; `op` is `leaf` in an empty slot.
	struct memo_entry { uint32_t op; id a, b, r; };
	// What a memo of `max_memo` entries does.
	enum class memo_policy { give_up, clear };
	// The most live nodes the ids can name.
	static constexpr size_t max_ids = UINT32_MAX;

	// Linear probing reads the low bits, so every input bit must reach
	// them: the finalizer of MurmurHash3.
	static size_t hash(uint32_t x, uint32_t y, uint32_t z) {
		uint64_t h = x;
		h = h * 0x9E3779B97F4A7C15ull + y;
		h = h * 0x9E3779B97F4A7C15ull + z;
		h ^= h >> 33;
		h *= 0xFF51AFD7ED558CCDull;
		h ^= h >> 33;
		h *= 0xC4CEB9FE1A85EC53ull;
		h ^= h >> 33;
		return (size_t)h;
	}

	// Every node by id, freed ones included (their var is `freed`).
	std::vector<nd> nodes{ { leaf, F, F }, { leaf, T, T } };
	// The ids freed by collect(), reused by mk() first.
	std::vector<id> free_ids;
	// The hash-consing table and the memo, open addressing with linear
	// probing over a power of two of slots; a unique slot holds a node id,
	// F for none, since the leaves are never looked up. collect() rebuilds
	// both rather than erasing from them.
	std::vector<id> unique_slots;
	std::vector<memo_entry> memo_slots;
	size_t unique_count = 0, memo_count = 0;
	// The node budget and the memo budget (0 for no bound).
	size_t max_nodes, max_memo;
	memo_policy on_max_memo;
	// mk() makes no node past this many live ones: max_nodes, or less
	// while grow_at_most() bounds the work under way
	size_t limit;
	bool full = false;
	using clock = std::chrono::steady_clock;
	clock::time_point deadline = clock::time_point::max();
	bool late = false;
	// the clock is read once per this many new nodes or memo entries
	uint32_t until_clock = 0;
	// wants_collect() once this many nodes are live; never before the
	// table first fills, so that a table that never does costs nothing
	size_t next_collect = SIZE_MAX;
	// How many collect() and clear_memo() calls ran.
	size_t collections = 0;
	size_t memo_clears = 0;
	// The memo op codes of quantify_kept() per mask and quantifier, and of
	// rename_kept() per renaming, from 4 on (0 to 3 are apply() and neg()).
	std::map<std::pair<std::vector<bool>, bool>, uint32_t> quantify_ops;
	std::map<std::vector<uint32_t>, uint32_t> rename_ops;
	// The memo op codes given to callers (caller_op).
	uint32_t caller_ops = 0;
	// For tests: the nodes quantify(), composed() and their kept variants
	// walked without a remembered result, in every table; with
	// `keep_walks` false the kept variants remember nothing, as the plain
	// ones.
	static inline size_t walks = 0;
	static inline bool keep_walks = true;

	// A table of at most `cap` live nodes and a memo of at most `memo_cap`
	// entries (0 for no bound), handled by `on_memo_cap` once it is reached.
	explicit data_bdd(size_t cap, size_t memo_cap = 0,
		memo_policy on_memo_cap = memo_policy::give_up)
		: unique_slots(1024, F), memo_slots(1024, { leaf, 0, 0, 0 }),
		max_nodes(cap), max_memo(memo_cap), on_max_memo(on_memo_cap),
		limit(cap) {}

	// The live nodes, the two leaves included.
	size_t size() const { return nodes.size() - free_ids.size(); }
	// The nodes that can still be made.
	size_t room() const { return max_nodes - std::min(size(), max_nodes); }
	// The memo entries and the hash-consed nodes held.
	size_t memo_size() const { return memo_count; }
	size_t unique_size() const { return unique_count; }

	// Fills the table once the time `t` passes.
	void stop_at(clock::time_point t) { deadline = t; }
	// Whether the deadline passed; it then fills the table. Every 2^14
	// calls it also checks the limits of the command (global_limits.h),
	// which end the work at once.
	bool passed_deadline() {
		if (until_clock--) return late;
		until_clock = 1u << 14;
		check_limits();
		if (deadline == clock::time_point::max()) return late;
		if (clock::now() >= deadline) late = full = true;
		return late;
	}

	// Lets at most `n` more nodes be live until grow_freely().
	void grow_at_most(size_t n) { limit = std::min(max_nodes, size() + n); }
	// Lifts the bound of grow_at_most() back to `max_nodes`.
	void grow_freely() { limit = max_nodes; }

	// The slot of node (v, lo, hi) in the unique table, or the empty slot
	// where it goes.
	size_t unique_slot(uint32_t v, id lo, id hi) const {
		const size_t mask = unique_slots.size() - 1;
		size_t i = hash(v, lo, hi) & mask;
		for (id n; (n = unique_slots[i]) != F; i = (i + 1) & mask) {
			const nd& x = nodes[n];
			if (x.var == v && x.lo == lo && x.hi == hi) break;
		}
		return i;
	}
	// Rehashes every live node into a unique table of `slots` slots, a
	// power of two.
	void rebuild_unique(size_t slots) {
		unique_slots.assign(slots, F);
		for (id n = 2; n < nodes.size(); ++n)
			if (const nd& x = nodes[n]; x.var != freed)
				unique_slots[unique_slot(x.var, x.lo, x.hi)] = n;
	}

	// The memo slot of (op, a, b), or the empty slot where it goes.
	size_t memo_slot(uint32_t op, id a, id b) const {
		const size_t mask = memo_slots.size() - 1;
		size_t i = hash(op, a, b) & mask;
		for (; memo_slots[i].op != leaf; i = (i + 1) & mask) {
			const memo_entry& e = memo_slots[i];
			if (e.op == op && e.a == a && e.b == b) break;
		}
		return i;
	}
	// The remembered result of (op, a, b), or nullptr; the pointer is
	// valid until the memo next changes.
	const id* recall(uint32_t op, id a, id b) const {
		const memo_entry& e = memo_slots[memo_slot(op, a, b)];
		return e.op == leaf ? nullptr : &e.r;
	}
	// Records r as the result of (op, a, b), growing the memo as needed;
	// may set `full` (memo budget under give_up, or the deadline) or clear
	// the memo (memo budget under clear).
	void remember(uint32_t op, id a, id b, id r) {
		memo_entry& e = memo_slots[memo_slot(op, a, b)];
		if (e.op == leaf) ++memo_count;
		e = { op, a, b, r };
		if (memo_count * 3 > memo_slots.size() * 2)
			rebuild_memo(memo_slots.size() * 2, [](id) { return true; });
		if (max_memo && memo_count >= max_memo) {
			if (on_max_memo == memo_policy::give_up) full = true;
			else clear_memo();
		}
		passed_deadline();
	}
	// Empties the memo and gives its slots back.
	void clear_memo() {
		std::vector<memo_entry>(1024, { leaf, 0, 0, 0 }).swap(memo_slots);
		memo_count = 0;
		++memo_clears;
	}
	// Rehashes the memo into `slots` slots, a power of two, keeping the
	// entries whose arguments and result `keep`.
	template <typename Keep>
	void rebuild_memo(size_t slots, Keep&& keep) {
		std::vector<memo_entry> old(slots, { leaf, 0, 0, 0 });
		old.swap(memo_slots);
		memo_count = 0;
		for (const memo_entry& e : old)
			if (e.op != leaf && keep(e.a) && keep(e.b) && keep(e.r)) {
				memo_slots[memo_slot(e.op, e.a, e.b)] = e;
				++memo_count;
			}
	}

	// The unique node `v` ? hi : lo (lo itself when lo == hi). Past the
	// node limit or the deadline it sets `full` and returns F. The
	// children must have variables after `v`.
	id mk(uint32_t v, id lo, id hi) {
		if (lo == hi) return lo;
		const size_t i = unique_slot(v, lo, hi);
		if (unique_slots[i] != F) return unique_slots[i];
		if (size() >= limit || passed_deadline()) { full = true; return F; }
		id n;
		if (free_ids.empty()) {
			n = (id)nodes.size();
			nodes.push_back({ v, lo, hi });
		} else {
			n = free_ids.back();
			free_ids.pop_back();
			nodes[n] = { v, lo, hi };
		}
		unique_slots[i] = n;
		if (++unique_count * 3 > unique_slots.size() * 2)
			rebuild_unique(unique_slots.size() * 2);
		return n;
	}
	// The literal of variable `v`, positive or negated.
	id var(uint32_t v, bool pos = true) {
		return pos ? mk(v, F, T) : mk(v, T, F);
	}
	// op 0 conjunction, 1 disjunction, 3 exclusive or (2 is neg()'s memo
	// key); memoized, F once `full`
	id apply(uint32_t op, id a, id b) {
		if (op == 0) {
			if (a == F || b == F) return F;
			if (a == T) return b;
			if (b == T || a == b) return a;
		} else if (op == 1) {
			if (a == T || b == T) return T;
			if (a == F) return b;
			if (b == F || a == b) return a;
		} else {
			if (a == b) return F;
			if (a == F) return b;
			if (b == F) return a;
			if (a == T) return neg(b);
			if (b == T) return neg(a);
		}
		if (full) return F;
		// a freed operand is a region that was not a root of collect()
		assert(nodes[a].var != freed && nodes[b].var != freed);
		if (a > b) std::swap(a, b);
		if (const id* r = recall(op, a, b)) return *r;
		const nd x = nodes[a], y = nodes[b];
		const uint32_t v = std::min(x.var, y.var);
		const id lo = apply(op, x.var == v ? x.lo : a, y.var == v ? y.lo : b);
		const id hi = apply(op, x.var == v ? x.hi : a, y.var == v ? y.hi : b);
		const id r = mk(v, lo, hi);
		if (!full) remember(op, a, b, r);
		return r;
	}
	// The Boolean connectives over apply(); each is F once `full`.
	id conj(id a, id b) { return apply(0, a, b); }
	id disj(id a, id b) { return apply(1, a, b); }
	id exor(id a, id b) { return apply(3, a, b); }
	id iff(id a, id b) { return neg(exor(a, b)); }
	id ite(id c, id a, id b) { return disj(conj(c, a), conj(neg(c), b)); }
	// The complement of `a`; memoized, F once `full`.
	id neg(id a) {
		if (a <= T) return a == T ? F : T;
		if (full) return F;
		assert(nodes[a].var != freed);
		if (const id* r = recall(2, a, F)) return *r;
		const nd x = nodes[a];
		const id r = mk(x.var, neg(x.lo), neg(x.hi));
		if (!full) remember(2, a, F, r);
		return r;
	}
	// Quantifies the variables flagged in `qs`, existentially when
	// `exists`, else universally, with the variables that `known` gives, 0 or 1,
	// put in: only what they leave of `a` is walked.
	id quantify(id a, const std::vector<bool>& qs, bool exists,
		const std::vector<int>* known = nullptr)
	{
		std::unordered_map<id, id> seen;
		std::function<id(id)> go = [&](id n) -> id {
			if (n <= T || full) return n <= T ? n : F;
			if (auto it = seen.find(n); it != seen.end()) return it->second;
			++walks;
			const nd x = nodes[n];
			if (const int is = known ? (*known)[x.var] : -1; is >= 0) {
				const id r = go(is ? x.hi : x.lo);
				seen.emplace(n, r);
				return r;
			}
			const id lo = go(x.lo), hi = go(x.hi);
			const id r = x.var < qs.size() && qs[x.var]
				? apply(exists ? 1 : 0, lo, hi) : mk(x.var, lo, hi);
			seen.emplace(n, r);
			return r;
		};
		return go(a);
	}
	// `v ? hi : lo`, where these may read variables before v.
	id choice(uint32_t v, id lo, id hi) {
		return v < nodes[lo].var && v < nodes[hi].var ? mk(v, lo, hi)
			: ite(var(v), hi, lo);
	}
	// `a` with the function at(v) in place of each variable v; `leaf` when at(v) is
	// `leaf` for a variable that is met. What becomes of a node is remembered in
	// `found`: a map, or a memo op code for these functions alone. The walk ends
	// with the first variable that fails and with a full table: nothing more is
	// remembered then, so it would take each path to a node again.
	id composed(id a, auto&& at, auto&& found) {
		constexpr bool in_memo
			= std::is_integral_v<std::remove_cvref_t<decltype(found)>>;
		bool ok = true;
		auto go = [&](auto&& self, id n) -> id {
			if (n <= T || full || !ok) return n <= T ? n : F;
			if constexpr (in_memo) {
				if (const id* r = recall(found, n, F)) return *r;
			} else if (auto it = found.find(n); it != found.end())
				return it->second;
			++walks;
			const nd x = nodes[n];
			const id by = at(x.var);
			if (by == leaf) ok = false;
			if (!ok) return F;
			const id lo = self(self, x.lo),
				hi = by == F ? lo : self(self, x.hi);
			const nd y = nodes[by];
			const id r = y.lo == F && y.hi == T ? choice(y.var, lo, hi)
				: ite(by, hi, lo);
			if (!ok || full) return r;
			if constexpr (in_memo) remember(found, n, F, r);
			else found.emplace(n, r);
			return r;
		};
		const id r = go(go, a);
		return ok ? r : leaf;
	}
	id composed(id a, auto&& at) {
		return composed(a, at, std::unordered_map<id, id>());
	}
	// Every variable v of `a` renamed to[v]; false in `ok` when to[v] is
	// `leaf` for one that is met.
	id rename(id a, const std::vector<uint32_t>& to, bool& ok) {
		return rename_kept(a, to, ok, std::unordered_map<id, id>());
	}
	// The memo op code of `key` in `ops`, a new one for a new key.
	template <typename Key>
	uint32_t op_of(std::map<Key, uint32_t>& ops, const Key& key) {
		return ops.try_emplace(key, next_op()).first->second;
	}
	// The first op code no operation has yet.
	uint32_t next_op() const {
		return 4 + (uint32_t)(quantify_ops.size() + rename_ops.size())
			+ caller_ops;
	}
	// A memo op code of its own for a caller that remembers the results of an
	// operation it builds from these (recall, remember).
	uint32_t caller_op() {
		const uint32_t op = next_op();
		++caller_ops;
		return op;
	}
	// The memo op code of quantify_kept() for mask `qs` and quantifier
	// `exists`, and of rename_kept() for renaming `to`. The lookup reads the
	// whole key: a caller that quantifies or renames by one key many times
	// looks its code up once and passes it.
	uint32_t quantify_op(const std::vector<bool>& qs, bool exists) {
		return op_of(quantify_ops, std::pair{ qs, exists });
	}
	uint32_t rename_op(const std::vector<uint32_t>& to) {
		return op_of(rename_ops, to);
	}
	// quantify(), remembering the result of each node it walks in the
	// memo, under an op code of its own per mask and quantifier: a later
	// quantification of a function sharing nodes with this one walks only
	// the nodes not met before. The entries go as those of apply() do.
	id quantify_kept(id a, const std::vector<bool>& qs, bool exists) {
		if (!keep_walks) return quantify(a, qs, exists);
		return quantify_kept(a, qs, exists, quantify_op(qs, exists));
	}
	// quantify_kept() under `op`, the code quantify_op(qs, exists) gave.
	id quantify_kept(id a, const std::vector<bool>& qs, bool exists,
		uint32_t op)
	{
		if (!keep_walks) return quantify(a, qs, exists);
		std::function<id(id)> go = [&](id n) -> id {
			if (n <= T || full) return n <= T ? n : F;
			if (const id* r = recall(op, n, F)) return *r;
			++walks;
			const nd x = nodes[n];
			const id lo = go(x.lo), hi = go(x.hi);
			const id r = x.var < qs.size() && qs[x.var]
				? apply(exists ? 1 : 0, lo, hi) : mk(x.var, lo, hi);
			if (!full) remember(op, n, F, r);
			return r;
		};
		return go(a);
	}
	// rename(), remembering results as quantify_kept() does; a node whose
	// renaming fails is not remembered.
	id rename_kept(id a, const std::vector<uint32_t>& to, bool& ok) {
		if (!keep_walks) return rename(a, to, ok);
		return rename_kept(a, to, ok, rename_op(to));
	}
	// rename_kept() under `op`, the code rename_op(to) gave.
	id rename_kept(id a, const std::vector<uint32_t>& to, bool& ok, auto&& op) {
		if constexpr (std::is_integral_v<std::remove_cvref_t<decltype(op)>>)
			if (!keep_walks) return rename(a, to, ok);
		const id r = composed(a, [&](uint32_t v) {
			return v < to.size() && to[v] != leaf ? var(to[v]) : leaf; }, op);
		ok = ok && r != leaf;
		return ok ? r : F;
	}

	// Calls f(n) once for each node of `a`; how many there are.
	size_t each_node(id a, auto&& f) const {
		std::unordered_set<id> seen;
		std::vector<id> todo{ a };
		while (!todo.empty()) {
			const id n = todo.back();
			todo.pop_back();
			if (n <= T || !seen.insert(n).second) continue;
			f(nodes[n]);
			todo.push_back(nodes[n].lo);
			todo.push_back(nodes[n].hi);
		}
		return seen.size();
	}

	// The variables `a` reads.
	std::set<uint32_t> support(id a) const {
		std::set<uint32_t> vs;
		each_node(a, [&](const auto& n) { vs.insert(n.var); });
		return vs;
	}

	// Which of the first `vars` variables are false wherever `a` holds.
	std::vector<bool> false_in(id a, uint32_t vars) const {
		std::vector<bool> out(vars, true);
		// a way through `a` that leaves out variables leaves them open
		std::vector<int64_t> open(size_t{ vars } + 1);
		auto way = [&](uint32_t from, id to) {
			if (to == F) return;
			++open[std::min(from, vars)];
			--open[to == T ? vars : std::min<uint32_t>(nodes[to].var, vars)];
		};
		way(0, a);
		each_node(a, [&](const auto& n) {
			if (n.hi != F && n.var < vars) out[n.var] = false;
			way(n.var + 1, n.lo), way(n.var + 1, n.hi);
		});
		for (uint32_t v = 0; v < vars; ++v) {
			if (v) open[v] += open[v - 1];
			if (open[v]) out[v] = false;
		}
		return out;
	}

	// Whether the table is full enough that a caller holding its roots at
	// hand should collect().
	bool wants_collect() const { return size() >= next_collect; }

	// Whether work that began with `before` nodes of room and ran out of
	// them is worth redoing after a collect(): only when the room more
	// than doubled, which also bounds how often it is redone, and at most
	// three quarters of the table stay live. Past that, the work that
	// follows runs out again after a few steps, each paying a collection.
	bool worth_redoing(size_t before) const {
		return !late && room() > 2 * before
			&& size() <= max_nodes / 4 * 3;
	}

	// Frees every node that no root reaches: `each_root(mark)` calls
	// mark(r) for every root r. Memo entries naming a freed node go, and
	// `full` is cleared. Returns the nodes freed.
	template <typename Roots>
	size_t collect(Roots&& each_root) {
		std::vector<bool> live(nodes.size(), false);
		live[F] = live[T] = true;
		std::vector<id> todo;
		auto mark = [&](id r) {
			if (r < nodes.size() && !live[r]) {
				live[r] = true;
				todo.push_back(r);
			}
		};
		each_root(mark);
		while (!todo.empty()) {
			const nd x = nodes[todo.back()];
			todo.pop_back();
			mark(x.lo);
			mark(x.hi);
		}
		size_t freed_now = 0;
		for (id n = 2; n < nodes.size(); ++n) {
			nd& x = nodes[n];
			if (live[n] || x.var == freed) continue;
			x = { freed, F, F };
			free_ids.push_back(n);
			++freed_now;
		}
		// the fewest slots that keep the tables at most half full
		auto slots = [](size_t entries) {
			size_t n = 1024;
			while (n < 2 * entries) n *= 2;
			return n;
		};
		unique_count = size() - 2;
		rebuild_unique(slots(unique_count));
		rebuild_memo(slots(memo_count), [&](id n) { return live[n]; });
		full = late;
		++collections;
		// the next collection once half the room left is used, and not
		// before an eighth of the table is: past seven eighths live, only
		// a full table collects
		next_collect = std::max(max_nodes / 2,
			size() + std::max(room() / 2, max_nodes / 8));
		return freed_now;
	}
};

// Circuits over bit vectors of data_bdd functions, least significant bit
// first, with unsigned modular semantics.
namespace bit_circuits {

// A bit vector, least significant bit first.
using bits = std::vector<data_bdd::id>;

// x + y + carry, modulo 2^n.
inline bits add(data_bdd& bdd, const bits& x, const bits& y,
	data_bdd::id carry = data_bdd::F)
{
	bits out(x.size());
	for (size_t i = 0; i < x.size(); ++i) {
		const data_bdd::id h = bdd.exor(x[i], y[i]);
		out[i] = bdd.exor(h, carry);
		carry = bdd.disj(bdd.conj(x[i], y[i]), bdd.conj(carry, h));
	}
	return out;
}

// x - y, modulo 2^n.
inline bits sub(data_bdd& bdd, const bits& x, const bits& y) {
	bits ny(y.size());
	for (size_t i = 0; i < y.size(); ++i) ny[i] = bdd.neg(y[i]);
	return add(bdd, x, ny, data_bdd::T);
}

// x < y, unsigned.
inline data_bdd::id less(data_bdd& bdd, const bits& x, const bits& y) {
	data_bdd::id lt = data_bdd::F;
	for (size_t i = 0; i < x.size(); ++i)
		lt = bdd.disj(bdd.conj(bdd.neg(x[i]), y[i]),
			bdd.conj(bdd.iff(x[i], y[i]), lt));
	return lt;
}

// x == y, bit by bit.
inline data_bdd::id same(data_bdd& bdd, const bits& x, const bits& y) {
	data_bdd::id r = data_bdd::T;
	for (size_t i = 0; i < x.size(); ++i)
		r = bdd.conj(r, bdd.iff(x[i], y[i]));
	return r;
}

// c ? x : y, bit by bit.
inline bits select(data_bdd& bdd, data_bdd::id c, const bits& x,
	const bits& y)
{
	bits out(x.size());
	for (size_t i = 0; i < x.size(); ++i) out[i] = bdd.ite(c, x[i], y[i]);
	return out;
}

// The distance 2^j a shift moves by when bit j of its amount is set, if it
// is below the width n; 0 when it is not, so nothing is left. 2^j is
// computed as a W only while it fits one: a larger 2^j exceeds every width
// a W holds. W is size_t in shifted(); a test also takes a 32-bit W, the
// size_t of a 32-bit target.
template <typename W>
constexpr W shift_distance(size_t j, W n) {
	if (j >= (size_t) std::numeric_limits<W>::digits) return 0;
	const W d = W{1} << j;
	return d < n ? d : 0;
}

// x shifted by y: left towards the high bits, else right, logically; by n
// or more, 0.
inline bits shifted(data_bdd& bdd, const bits& x, const bits& y, bool left) {
	const size_t n = x.size();
	bits r = x;
	for (size_t j = 0; j < y.size(); ++j) {
		bits moved(n, data_bdd::F);
		if (const size_t d = shift_distance(j, n); d != 0) {
			for (size_t i = 0; i < n; ++i) {
				if (left && i >= d) moved[i] = r[i - d];
				if (!left && i + d < n) moved[i] = r[i + d];
			}
		}
		r = select(bdd, y[j], moved, r);
	}
	return r;
}

// The nodes worth spending on x * y (`product`), x / y or x % y where another
// method follows: `room`, but at most 2^16 when two values wider than 8 bits
// meet, of which neither is a constant and which are not the same factor
// twice. The BDD of those grows about threefold with every bit, whatever the
// order of its variables: with the bits of the operands side by side a product
// has 11 thousand nodes at 8 bits, 85 thousand at 10, 600 thousand at 12, and a
// quotient five times as many. One that fits is then quantified and renamed
// in every round of a game, which costs more than building it. By a constant,
// and where the operands hold few variables, it stays small and fits.
inline size_t worthwhile_nodes(const bits& x, const bits& y, bool product,
	size_t room)
{
	auto constant = [](const bits& v) {
		return std::all_of(v.begin(), v.end(), [](data_bdd::id b) {
			return b == data_bdd::F || b == data_bdd::T; }); };
	if (x.size() <= 8 || constant(x) || constant(y) || (product && x == y))
		return room;
	return std::min(room, size_t{1} << 16);
}

// x * y modulo 2^n by shift and add; false when more than `cap` nodes are
// live on the way, since a product may grow the table exponentially.
inline bool mul(data_bdd& bdd, const bits& x, const bits& y, size_t cap,
	bits& out)
{
	const size_t n = x.size();
	out.assign(n, data_bdd::F);
	for (size_t i = 0; i < n; ++i) {
		if (y[i] == data_bdd::F) continue;
		bits part(n, data_bdd::F);
		for (size_t j = i; j < n; ++j)
			part[j] = bdd.conj(x[j - i], y[i]);
		out = add(bdd, out, part);
		if (bdd.full || bdd.size() > cap) return false;
	}
	return true;
}

// x / y and x % y by restoring division, with the semantics of the
// bitvector algebra (unsigned, as SMT-LIB's bvudiv and bvurem): by 0 every
// bit of the quotient is set and the remainder is x. False when more than
// `cap` nodes are live on the way, since a quotient may grow the table
// exponentially.
inline bool divide(data_bdd& bdd, const bits& x, const bits& y, size_t cap,
	bits& quotient, bits& remainder)
{
	const size_t n = x.size();
	// The partial remainder takes one bit more than the operands: before
	// each shift it is below y, or y is 0 and it holds the high bits of x,
	// so the shift keeps it below 2^(n+1).
	bits r(n + 1, data_bdd::F), d = y;
	d.push_back(data_bdd::F);
	quotient.assign(n, data_bdd::F);
	for (size_t i = n; i-- > 0; ) {
		for (size_t j = n; j > 0; --j) r[j] = r[j - 1];
		r[0] = x[i];
		const data_bdd::id fits = bdd.neg(less(bdd, r, d));
		r = select(bdd, fits, sub(bdd, r, d), r);
		quotient[i] = fits;
		if (bdd.full || bdd.size() > cap) return false;
	}
	remainder.assign(r.begin(), r.begin() + static_cast<std::ptrdiff_t>(n));
	return true;
}

} // namespace bit_circuits

/// An order of the variables 0 to @p n - 1 for the table of a function, in which the
/// variables of each of its parts @p parts stand close to each other. The table grows
/// with what a part leaves open at a place, and not with the number of parts, where
/// each of them is read in one go. Every variable moves to the middle of the parts it
/// stands in, as long as that makes the parts shorter. A short part pulls harder, by the
/// square of its length: a long one would draw all its variables to one place, away
/// from the short ones they stand in.
inline std::vector<uint32_t> close_order(uint32_t n,
	const std::vector<std::vector<uint32_t>>& parts)
{
	std::vector<uint32_t> order(n), place(n);
	std::iota(order.begin(), order.end(), 0u);
	place = order;
	auto length = [&](const std::vector<uint32_t>& at) {
		uint64_t all = 0;
		for (const auto& p : parts) {
			const auto [lo, hi] = std::ranges::minmax(p, {},
				[&](uint32_t v) { return at[v]; });
			all += at[hi] - at[lo];
		}
		return all;
	};
	// whole numbers, so that every machine finds the same order
	for (uint64_t now = length(place); ; ) {
		check_limits();
		std::vector<uint64_t> pulled(n, 0), by(n, 0);
		for (const auto& p : parts) {
			uint64_t middle = 0;
			for (uint32_t v : p) middle += place[v];
			middle = (middle << 8) / p.size();
			const uint64_t pull = std::max<uint64_t>(1,
				(uint64_t{1} << 16) / (p.size() * p.size()));
			for (uint32_t v : p) pulled[v] += middle * pull, by[v] += pull;
		}
		std::vector<uint32_t> next = order, at(n);
		std::ranges::stable_sort(next, {}, [&](uint32_t v) {
			return by[v] ? pulled[v] / by[v] : uint64_t{ place[v] } << 8; });
		for (uint32_t i = 0; i < n; ++i) at[next[i]] = i;
		const uint64_t then = length(at);
		if (then >= now) return order;
		now = then, order = std::move(next), place = std::move(at);
	}
}

/// The places of the bits of several numbers in a table. The numbers that one atom reads
/// stand side by side, bit i of each beside bit i of the others, as a carry and `x = y`
/// need it. So do the numbers of one junction that are read in parts: `x & 4 = 4` and
/// `y & 4 = 4` can tie one bit of x to that bit of y, and so on for every bit. Other
/// numbers do not: a table that compares many numbers with constants would carry from one
/// bit to the next what it has read of all of them. These groups stand one after the
/// other, near those they share a junction with (close_order).
struct bit_places {
	/// For each number the place of its bit 0, and the way from one bit to the next.
	std::vector<size_t> first, step;
	/// How many places are in use.
	size_t bits = 0;

	/// @p widths of the numbers, @p joined those that one atom reads, @p junctions a
	/// range with the numbers that each junction reads, which is not gone through where
	/// all are joined and none is read in parts. The places are counted from @p from.
	/// @p in_parts says of each number, or of one of its group, that it is read in parts;
	/// it is empty where none is.
	void lay_out(const std::vector<size_t>& widths, index_groups& joined,
		auto&& junctions, size_t from = 0, const std::vector<bool>& in_parts = {})
	{
		std::vector<bool> parted(widths.size(), false);
		for (size_t v = 0; v < in_parts.size(); ++v)
			if (in_parts[v]) parted[joined.root(v)] = true;
		if (std::ranges::find(parted, true) != parted.end())
			for (const auto& read : junctions) {
				// The root that the others are joined to stays one.
				size_t one = widths.size();
				for (size_t v : read) {
					const size_t root = joined.root(v);
					if (!parted[root]) continue;
					if (one == widths.size()) one = root;
					joined.join(root, one);
				}
			}
		std::vector<size_t> all(widths.size());
		std::iota(all.begin(), all.end(), size_t{ 0 });
		const std::vector<size_t> group = joined.numbers();
		const std::vector<std::vector<size_t>> groups = joined.split(all);
		std::vector<std::vector<uint32_t>> parts;
		if (groups.size() > 1) for (const auto& read : junctions) {
			std::set<uint32_t> part;
			for (size_t v : read) part.insert(static_cast<uint32_t>(group[v]));
			if (part.size() > 1) parts.emplace_back(part.begin(), part.end());
		}
		first.resize(widths.size());
		step.resize(widths.size());
		for (uint32_t g : close_order(static_cast<uint32_t>(groups.size()), parts)) {
			size_t slices = 0;
			for (size_t i = 0; size_t v : groups[g]) {
				first[v] = from + bits + i++;
				step[v] = groups[g].size();
				slices = std::max(slices, widths[v]);
			}
			bits += slices * groups[g].size();
		}
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BACKENDS__BDDS__DATA_BDD_H__
