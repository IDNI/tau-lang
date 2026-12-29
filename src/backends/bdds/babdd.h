// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BACKENDS__BDDS__BABDD_H__
#define __IDNI__TAU__BACKENDS__BDDS__BABDD_H__

#include <vector>
#include <map>
#include <set>
#include <unordered_map>
#include <array>
#include <cstdint>
#include <cassert>
#include <stdexcept>
#include <memory>
#include <new>
#include <functional>
#include <algorithm>
#include <ostream>
#include <string>
#include <cmath>
#include <algorithm>
#include <iostream>
#include <limits>
#include <span>
#include <bit>
#include <utility>

#include "backends/bdds/var_dict.h"
#include "boolean_algebras/bool_ba.h"
#include "global_limits.h"
#include "own_stack.h"

namespace idni::tau_lang {

/// Signed BDD literal / variable index type.
typedef int32_t int_t;
/// Unsigned BDD variable index type.
typedef uint32_t uint_t;
/// Shorthand for a shared pointer.
template<typename T> using sp = std::shared_ptr<T>;

/**
 * @brief Raised when a bdd node table had no id left for a new node.
 *
 * An explicitly packed table holds at most 2^idW entries. The node
 * that does not fit is not interned: F takes its place, and while the flag
 * is up every memoized operation answers F, so the result is unknown. No
 * memo, handle table or constant cache takes a write meanwhile, so what they
 * hold still describes exactly what it did before. The unit-of-work
 * boundaries turn the flag into an error without a value, empty the tree
 * caches the unknown result may have reached, lower the flag and free what
 * no handle holds (take_bdd_node_table_exhausted in tau_memory_budget.h).
 */
inline bool bdd_node_table_exhausted = false;

/// The collectors of the bdd engines bdd_init has seeded, one per engine.
inline std::vector<void (*)(bool)>& bdd_collectors() {
	static std::vector<void (*)(bool)> collectors;
	return collectors;
}

/**
 * @brief Frees, in every bdd engine, the handles only its handle tables hold
 * and the nodes no other handle reaches (bdd_handle::collect).
 *
 * Only between units of work: a bdd reference kept anywhere but in a handle
 * may name a freed node afterwards.
 */
inline void collect_bdd_tables(bool force = true) {
	for (auto collect : bdd_collectors()) collect(force);
}

// A BDD literal is a signed variable id: positive = the variable, negative
// = its complement. These two convert across that boundary once.
/// @brief The variable of literal @p lit (its absolute value).
inline uint_t lit_var(int_t lit) {
	return static_cast<uint_t>(lit > 0 ? lit : -lit);
}
/// @brief The literal of variable @p v, negated when @p neg is true.
inline int_t signed_lit(uint_t v, bool neg) {
	return neg ? -static_cast<int_t>(v) : static_cast<int_t>(v);
}

#define neg_to_odd(x) (((x)<0?(((-(x))<<1)+1):((x)<<1)))
#define hash_pair(x, y) fpairing(neg_to_odd(x), neg_to_odd(y))
#define hash_tri(x, y, z) fpairing(hash_pair(x, y), neg_to_odd(z))
#define hash_upair(x, y) fpairing(x, y)
#define hash_utri(x, y, z) fpairing(hash_upair(x, y), z)

// Cantor pairing function: maps a pair of naturals to a single
// natural injectively; used as the hash combiner for node hashing.
inline std::uint64_t fpairing(std::uint64_t x, std::uint64_t y) {
	const std::uint64_t z = x + y;
	return y+((z * (z + 1))>>1);
}

/// What an engine can be asked for beside its widths.
enum bdd_params {
	/// a cap on the universe's size and a hook that stops an operation, over
	/// Bool only (see bdd_node_cap)
	NODE_CAP = (1u << 0)
};

/// The options of a bdd instantiation, made by bdd_options::create.
template<uint8_t params = 0>
class bdd_options {
	constexpr bdd_options(auto idWidth, auto shiftWidth, bool fixed = false) :
		idW(static_cast<uint8_t>(idWidth)), shiftW(static_cast<uint8_t>(shiftWidth)),
		fixed_ids(fixed) {}

public:
	// idW is the size, in bits, past which a default table is swept
	// between commands (bdd_handle::collect), and the exact id width of
	// an explicitly sized one (create(id, shift)).
	const uint8_t idW;
	const uint8_t shiftW;
	const bool fixed_ids;

	constexpr int id_bits() const {
		// An entry of V holds at least two references of 8 bytes or
		// more, so even SIZE_MAX bytes cannot use these top two index
		// bits. On a 32-bit target this leaves room for both flags and
		// a 32-bit shift in one 64-bit reference.
		return fixed_ids ? idW : std::numeric_limits<size_t>::digits - 2;
	}

	/// @brief Options with id width @p idWidth and shift width
	/// @p shiftWidth. The widths must sum to at most 62.
	constexpr static bdd_options
	create(const auto idWidth, const auto shiftWidth) {
		DBG(assert(idWidth + shiftWidth <= 62));
		return bdd_options(idWidth, shiftWidth, true);
	}

	/// @brief Default options: ids of id_bits() bits, which no table
	/// reaches before memory ends, and a shift that holds
	/// every variable add() accepts; idW is the size, in bits, past which
	/// collect sweeps the table.
	constexpr static bdd_options create() {
		return bdd_options(18, std::numeric_limits<uint_t>::digits);
	}

	constexpr bool has_node_cap() const {
		return (params & static_cast<uint8_t>(NODE_CAP)) != 0;
	}
};

/* Defines the reference type to reference a bdd_node in the bdd universe.
 *
 * Packed encoding:
 * - id:    index of the referenced entry in the universe vector V
 * - in:    input inverter -- the reference denotes the stored node with
 *          its high and low children exchanged
 * - out:   output inverter -- the reference denotes the complement of
 *          the stored function
 * - shift: the node's top variable. With shifters, V stores
 *          variable-free skeletons whose child references hold their
 *          variable RELATIVE to the parent's variable, so structurally
 *          equal bdds rooted at different variables share one entry.
 *          shift == 0 marks a leaf and is preserved by all rebasings.
 *
 * Relative to parent v, variable a is stored as a - (v - 1).
 */
template<int_t ID_WIDTH, int_t SHIFT_WIDTH>
struct bdd_reference {
	typedef std::conditional<ID_WIDTH + SHIFT_WIDTH <= 30,
					uint32_t, uint64_t>::type ref_type;
	ref_type in: 1 = 0;
	ref_type out: 1 = 0;
	ref_type shift: SHIFT_WIDTH = 0;
	ref_type id: ID_WIDTH = 0;

	// The masks make each bitfield store visibly fit its width. in/out are
	// 0/1 inverter flags, table_full() keeps an id below 2^ID_WIDTH, and the
	// asserts flag a value that does not fit.
	static constexpr ref_type flag_mask = 1;
	static constexpr ref_type shift_mask = (ref_type{1} << SHIFT_WIDTH) - 1;
	static constexpr ref_type id_mask = (ref_type{1} << ID_WIDTH) - 1;

	bdd_reference() = default;
	bdd_reference(auto in, auto out, auto id)
		: in(static_cast<ref_type>(in) & flag_mask),
		  out(static_cast<ref_type>(out) & flag_mask),
		  id(static_cast<ref_type>(id) & id_mask)
	{
		DBG(assert(static_cast<ref_type>(in) == this->in);)
		DBG(assert(static_cast<ref_type>(out) == this->out);)
		DBG(assert(static_cast<ref_type>(id) == this->id);)
	}
	bdd_reference(auto in, auto out, auto shift, auto id)
		: in(static_cast<ref_type>(in) & flag_mask),
		  out(static_cast<ref_type>(out) & flag_mask),
		  shift(static_cast<ref_type>(shift) & shift_mask),
		  id(static_cast<ref_type>(id) & id_mask)
	{
		DBG(assert(static_cast<ref_type>(in) == this->in);)
		DBG(assert(static_cast<ref_type>(out) == this->out);)
		DBG(assert(static_cast<ref_type>(shift) == this->shift);)
		DBG(assert(static_cast<ref_type>(id) == this->id);)
	}

	// id indexes the universe vector V; ID_WIDTH never exceeds size_t's
	// range, checked once here rather than at each V[n.id] use.
	size_t idx() const {
		DBG(assert(id <= static_cast<ref_type>(
			std::numeric_limits<size_t>::max())));
		return static_cast<size_t>(id);
	}

	bool operator==(const bdd_reference x) const {
		return in == x.in && out == x.out && shift == x.shift &&
		       id == x.id;
	}

	/// Lexicographic order on (in, out, shift, id).
	auto operator<=>(const bdd_reference x) const {
		if (in != x.in) return (int)in <=> (int)x.in;
		if (out != x.out) return (int)out <=> (int)x.out;
		if (shift != x.shift) return (long long)shift <=> (long long)x.shift;
		return (long long)id <=> (long long)x.id;
	}

	// Toggle the output inverter (denotes the complement function)
	static bdd_reference flip_out(const bdd_reference x) {
		return bdd_reference(x.in, x.out == 1 ? 0 : 1, x.shift, x.id);
	}

	// Rebase x's absolute top variable to parent-relative form, v
	// being the parent's variable; used when storing children in a
	// skeleton. Leaves (shift == 0) pass through unchanged.
	// v shares x.shift's width, so a shift-domain value never narrows.
	static bdd_reference to_shift_node(const bdd_reference x, ref_type v) {
		if(x.shift == 0) return x;
		return bdd_reference(x.in, x.out, x.shift - (v - 1), x.id);
	}

	// Inverse of to_shift_node: restore a parent-relative child
	// reference to absolute variable numbering, v being the parent's
	// variable; used when decoding a stored skeleton.
	static bdd_reference to_bdd_node(const bdd_reference x, ref_type v) {
		if(x.shift == 0) return x;
		return bdd_reference(x.in, x.out, x.shift + (v - 1), x.id);
	}

	/// 64-bit hash of every field of @p x, identical on every platform.
	static std::uint64_t hash(const bdd_reference x) {
		std::uint64_t seed = 0;
		hash_combine(seed, std::uint64_t{x.id} ^ (x.in ? grcprime : 0));
		hash_combine(seed, std::uint64_t{x.shift} ^ (x.out ? grcprime : 0));
		return seed;
	}
};

/* A BDD decision node: variable v with high child h (taken when v is
 * true) and low child l (v false). R is the reference type. This is
 * the decoded, absolute-variable view that bdd::get() reconstructs
 * from a stored node_skeleton. Its hash is computed when a table asks:
 * decoding runs far more often than hashing.
 */
template<typename R>
struct bdd_node {
	bdd_node(uint_t v, R h, R l) : v(v), h(h), l(l) {}
	uint_t v;
	R h, l;
	bool operator==(const auto& x) const {
		return v == x.v && h == x.h && l == x.l;
	}
};

/// A stored decision node with parent-relative child references.
template<typename R>
struct node_skeleton {
	node_skeleton(R h, R l) : h(h), l(l) {}
	R h, l;
	bool operator==(const auto& x) const {
		return h == x.h && l == x.l;
	}
};

} // namespace idni::tau_lang

namespace std {

// The node hashes are 64 bits on every platform. Only std::hash narrows them
// to size_t, which is 32 bits on wasm32.
template<typename R>
struct hash<idni::tau_lang::bdd_node<R>> {
	size_t operator()(auto& n) const {
		// The macro expands to an unqualified `fpairing`.
		using idni::tau_lang::fpairing;
		return static_cast<size_t>(
			hash_utri(n.v, R::hash(n.h), R::hash(n.l)));
	}
};

template<typename R>
struct hash<idni::tau_lang::node_skeleton<R>> {
	size_t operator()(auto& n) const {
		return static_cast<size_t>(
			idni::tau_lang::hash_upair(R::hash(n.h), R::hash(n.l)));
	}
};

template<idni::tau_lang::int_t IW, idni::tau_lang::int_t SW>
struct hash<array<idni::tau_lang::bdd_reference<IW, SW>, 2>> {
	size_t operator()(const auto& a) const {
		return static_cast<size_t>(idni::tau_lang::hash_upair(
			(idni::tau_lang::bdd_reference<IW, SW>::hash(a[0])),
			(idni::tau_lang::bdd_reference<IW, SW>::hash(a[1]))));
	}
};

template<idni::tau_lang::int_t IW, idni::tau_lang::int_t SW>
struct hash<idni::tau_lang::bdd_reference<IW, SW>> {
	size_t operator()(const auto& a) const {
		return static_cast<size_t>(
			idni::tau_lang::bdd_reference<IW, SW>::hash(a));
	}
};

template<idni::tau_lang::int_t IW, idni::tau_lang::int_t SW>
struct hash<pair<idni::tau_lang::bdd_reference<IW, SW>, idni::tau_lang::uint_t>> {
	size_t operator()(const auto& p) const {
		return static_cast<size_t>(idni::tau_lang::hash_upair(
			(hash<idni::tau_lang::bdd_reference<IW, SW>>{}(p.first)),
			p.second));
	}
};

template<idni::tau_lang::int_t IW, idni::tau_lang::int_t SW>
struct hash<pair<array<idni::tau_lang::bdd_reference<IW, SW>, 2>,
	idni::tau_lang::uint_t>>
{
	size_t operator()(const auto& p) const {
		return static_cast<size_t>(idni::tau_lang::hash_upair(
			(hash<array<idni::tau_lang::bdd_reference<IW, SW>, 2>>{}(
				p.first)), p.second));
	}
};

} // namespace std

namespace idni::tau_lang {

// Constants of a base algebra B.
template<typename B> B get_zero() { return B::zero(); }
template<typename B> B get_one() { return B::one(); }

template<typename B, bdd_options o = bdd_options<>::create()>
struct bdd;

/* A direct-mapped memo: a key has one slot and a newer entry replaces it, so
 * a result may be recomputed but is never misread. Doubles once half its
 * slots are used, up to 2^max_bits; find and end follow std::unordered_map.
 * A table the allocator refuses leaves the cache with the one it has, which
 * then counts as fully grown; with none yet, it stays empty and stores nothing.
 */
template<typename K, typename V, size_t max_bits = 25>
class bdd_cache {
public:
	using value_type = std::pair<K, V>;

	bdd_cache() = default;
	bdd_cache(bdd_cache&& o) noexcept { swap(o); }
	bdd_cache& operator=(bdd_cache&& o) noexcept {
		bdd_cache(std::move(o)).swap(*this);
		return *this;
	}

	const value_type* find(const K& k) const {
		if (!slots) return nullptr;
		const slot& s = slots[index(k)];
		return s.used && s.kv.first == k ? &s.kv : nullptr;
	}
	static constexpr const value_type* end() { return nullptr; }

	void emplace(const K& k, const V& v) {
		if (!full && (!slots || 2 * used >= capacity)) grow();
		if (!slots) return;
		slot& s = slots[index(k)];
		used += !s.used;
		s = { { k, v }, true };
	}

	size_t size() const { return used; }
	bool empty() const { return used == 0; }
	/// The bytes of its slots, which it allocates whole.
	size_t bytes() const { return capacity * sizeof(slot); }

private:
	struct slot {
		value_type kv{};
		bool used = false;
	};
	std::unique_ptr<slot[]> slots;
	size_t bits = 0, capacity = 0, used = 0;
	bool full = false;

	void swap(bdd_cache& o) noexcept {
		slots.swap(o.slots);
		std::swap(bits, o.bits), std::swap(capacity, o.capacity);
		std::swap(used, o.used), std::swap(full, o.full);
	}

	// The product's high bits: the pair hashes' low bits are weak.
	size_t index(const K& k) const {
		return static_cast<size_t>((static_cast<uint64_t>(std::hash<K>{}(k))
			* 0x9E3779B97F4A7C15ull) >> (64 - bits));
	}

	void grow() {
		const size_t new_bits = slots ? bits + 1 : std::min<size_t>(12, max_bits);
		const size_t new_capacity = size_t{ 1 } << new_bits;
		std::unique_ptr<slot[]> table(new (std::nothrow) slot[new_capacity]);
		if (!table) { full = true; return; }
		const std::unique_ptr<slot[]> old = std::exchange(slots, std::move(table));
		const size_t old_capacity = capacity;
		bits = new_bits, capacity = new_capacity, used = 0;
		full = bits >= max_bits;
		for (size_t i = 0; i < old_capacity; ++i) {
			slot& s = old[i];
			if (!s.used) continue;
			slot& t = slots[index(s.kv.first)];
			used += !t.used;
			t = std::move(s);
		}
	}
};

/* Open-addressed unique table over a universe's entry indices. A slot holds
 * index + 1 in its low index_bits (0 = empty) and a hash tag above, which
 * spares most probes a read of the entry. Doubles at half load.
 */
template<typename Node, typename Nodes, unsigned index_bits>
class bdd_unique_table {
public:
	static constexpr size_t npos = SIZE_MAX;

	constexpr explicit bdd_unique_table(const Nodes& nodes) : nodes(nodes) {}

	// The index of the entry equal to n, npos if none.
	size_t find(const Node& n) const {
		if (slots.empty()) return npos;
		const uint64_t m = mix(n);
		for (size_t i = home(m);; i = (i + 1) & (slots.size() - 1)) {
			const uint64_t s = slots[i];
			if (s == 0) return npos;
			const size_t idx = static_cast<size_t>((s & index_mask) - 1);
			if ((s & tag_mask) == tag(m) && n == nodes[idx]) return idx;
		}
	}

	// Records idx as the index of n, which the table does not hold.
	void emplace(const Node& n, size_t idx) {
		if (2 * (used + 1) > slots.size()) grow();
		place(mix(n), idx);
		++used;
	}

	size_t size() const { return used; }

	// Empties the table and releases its slots.
	void clear() {
		slots = std::vector<uint64_t>(), bits = initial_bits, used = 0;
	}

	// The bytes of its slots.
	size_t bytes() const { return slots.size() * sizeof(uint64_t); }

	// Exchanges the contents of two tables over the same entries.
	void swap(bdd_unique_table& t) noexcept {
		slots.swap(t.slots), std::swap(bits, t.bits), std::swap(used, t.used);
	}

private:
	static_assert(index_bits >= 1 && index_bits <= 64);
	static constexpr uint64_t index_mask = ~uint64_t{ 0 } >> (64 - index_bits);
	// Zero when index_bits is 64: every tag compares equal and no tag is kept.
	static constexpr uint64_t tag_mask = ~index_mask;
	static constexpr unsigned initial_bits = 15;
	const Nodes& nodes;
	std::vector<uint64_t> slots;
	unsigned bits = initial_bits;
	size_t used = 0;

	static uint64_t mix(const Node& n) {
		return static_cast<uint64_t>(std::hash<Node>{}(n))
			* 0x9E3779B97F4A7C15ull;
	}
	size_t home(uint64_t m) const {
		return static_cast<size_t>(m >> (64 - bits));
	}
	// The hash bits just below home's, in the tag position: the product's
	// low bits are weak.
	uint64_t tag(uint64_t m) const { return (m << bits) & tag_mask; }
	void place(uint64_t m, size_t idx) {
		size_t i = home(m);
		while (slots[i]) i = (i + 1) & (slots.size() - 1);
		slots[i] = tag(m) | (uint64_t{ idx } + 1);
	}
	// The new slots are allocated before bits changes: a failed allocation
	// leaves the table as it was.
	void grow() {
		std::vector<uint64_t> fresh(size_t{ 1 } << (bits + 1));
		const std::vector<uint64_t> old = std::exchange(slots,
			std::move(fresh));
		++bits;
		for (const uint64_t s : old) if (s) {
			const size_t idx = static_cast<size_t>((s & index_mask) - 1);
			place(mix(nodes[idx]), idx);
		}
	}
};

/* The node cap and the stop hook of a universe with NODE_CAP; a universe
 * without it has none of these members.
 */
template<bdd_options o, bool = o.has_node_cap()>
struct bdd_node_cap {};

template<bdd_options o>
struct bdd_node_cap<o, true> {
	// The size V may reach.
	inline static size_t node_cap = SIZE_MAX;
	// Raised by an insertion past node_cap, which stores nothing and gives
	// F. While it is up every memoised operation answers F and writes no
	// memo, as with a full table, so the universe and the memos stay exact.
	// The owner of the cap lowers it.
	inline static bool node_cap_reached = false;
	// Called, when set, once every stop_poll_interval calls of add; a true
	// answer raises stopped_by_hook, which acts as node_cap_reached does.
	// Its own flag, so that lowering node_cap_reached never lifts a stop.
	inline static bool (*stop_hook)() = nullptr;
	inline static bool stopped_by_hook = false;
	static constexpr uint32_t stop_poll_interval = 16384;
	inline static uint32_t poll_countdown = stop_poll_interval;
};

/* The BDD engine for Bool. Each option set owns a universe V of interned
 * node skeletons. Run bdd_init before use to seed entry 0, the sentinel
 * shared by T and F. A sweep frees entries no handle reaches for reuse.
 * The operation memos are direct-mapped (bdd_cache) and the unique table
 * uses open addressing (bdd_unique_table). Building a node polls the
 * command's limits. Walks that descend one level per variable run on
 * stacks of their own.
 */
template<bdd_options o>
struct bdd<Bool, o> : bdd_node<bdd_reference<o.id_bits(), o.shiftW>>,
		      bdd_node_cap<o> {
	using bdd_ref = bdd_reference<o.id_bits(), o.shiftW>;
	typedef bdd_node<bdd_ref> bdd_node_t;

	bdd(uint_t v, bdd_ref h, bdd_ref l) : bdd_node_t(v, h, l) {}
	explicit bdd(const auto& n) : bdd_node_t(n) {}

	using entry_t = node_skeleton<bdd_ref>;
	inline static std::vector<entry_t> V;
	// An entry's index plus one: at most 2^idW in an explicitly sized
	// table, so it fits idW + 1 bits; in a default one at most the number
	// of entries SIZE_MAX bytes hold.
	static constexpr unsigned index_bits = o.fixed_ids ? o.idW + 1u
		: static_cast<unsigned>(std::bit_width(
			std::numeric_limits<size_t>::max() / sizeof(entry_t)));
	inline static bdd_unique_table<entry_t, decltype(V), index_bits> Mn{ V };
	// The entries of V a sweep freed, reused before V grows; the smallest
	// id is at the back
	inline static std::vector<size_t> free_ids;
	inline static bdd_ref T, F;

	// T and F share sentinel entry 0.
	static bool leaf(bdd_ref x) { return x.id == 0; }

	static bool var_cmp(uint_t vl, uint_t vr) { return vl < vr; }
	// Strict reference order for bdd_and_many operand lists, agreeing
	// with ==; the out-inverted twin sorts first, so duplicates and
	// complement pairs end up adjacent after sorting (see am_sort)
	static bool (*am_cmp)(const bdd_ref&, const bdd_ref&);

	// Caches for bdd operations
	inline static bdd_cache<std::array<bdd_ref,2>, bdd_ref> and_memo;
	inline static std::unordered_map<std::vector<bdd_ref>, bdd_ref> and_many_memo;
	// The bytes of the operand lists and_many_memo keeps
	inline static uint64_t and_many_bytes = 0;
	inline static bdd_cache<std::array<bdd_ref,2>, bdd_ref> xor_memo;
	inline static bdd_cache<std::pair<bdd_ref, uint_t>, bdd_ref> all_memo;
	// and_exists's variable sets, rebased like its operands and numbered;
	// and_ex_memo's keys carry the number.
	inline static std::map<std::vector<uint_t>, uint_t> and_ex_sets;
	inline static bdd_cache<std::pair<std::array<bdd_ref, 2>, uint_t>,
		bdd_ref> and_ex_memo;

	// With a full table, a reached node cap or a stop, every memoized
	// operation answers F at once: the result is unknown anyway, and without
	// memo writes the recursion would otherwise not be bounded by the memos.
	static bool memos_off() {
		if constexpr (o.has_node_cap())
			return bdd_node_table_exhausted
				|| bdd::node_cap_reached || bdd::stopped_by_hook;
		else return bdd_node_table_exhausted;
	}

	static bool check_cache(bdd_ref& x, bdd_ref y, const auto& cache) {
		if (memos_off()) return x = F, true;
		auto d = std::min(x.shift, y.shift);
		if (auto it = cache.find({bdd_ref::to_shift_node(x, d),
					  bdd_ref::to_shift_node(y, d)});
			it != cache.end()) {
			x = bdd_ref::to_bdd_node(it->second, d);
			return true;
		} else return false;
	}

	static bool check_cache(bdd_ref& x, uint_t v, const auto& cache){
		if (memos_off()) return x = F, true;
		if (auto it = cache.find(
				{bdd_ref::to_shift_node(x, x.shift),
				 v - (x.shift - 1)}); it != cache.end()) {
			x = bdd_ref::to_bdd_node(it->second, x.shift);
			return true;
		} else return false;
	}

	static void update_cache(bdd_ref x, uint_t v, bdd_ref r, auto& cache) {
		if (memos_off()) return;
		cache.emplace(std::pair<bdd_ref, uint_t>{
				      bdd_ref::to_shift_node(x, x.shift),
				      v - (x.shift - 1)},
			      bdd_ref::to_shift_node(r, x.shift));
	}

	static void update_cache(bdd_ref x, bdd_ref y, bdd_ref r, auto &cache) {
		if (memos_off()) return;
		auto d = std::min(x.shift, y.shift);
		cache.emplace(std::array<bdd_ref, 2>{
				      bdd_ref::to_shift_node(x, d),
				      bdd_ref::to_shift_node(y, d)},
			      bdd_ref::to_shift_node(r, d));
	}

	static void mk_order_canonical(bdd_ref& x, bdd_ref& y) {
		if (x.id == y.id && x.shift > y.shift) std::swap(x, y);
		if(x.id > y.id) std::swap(x,y);
	}

	static bool negation_of(bdd_ref x, bdd_ref y) {
		return bdd_ref::flip_out(x) == y;
	}

	static bdd_ref add(bdd_node_t b) { return add(b.v, b.h, b.l); }

	// An explicitly sized table (bdd_options::create(id, shift)) has
	// idW-bit ids, which address at most 2^idW entries; the node that does
	// not fit stays out of the table (see bdd_node_table_exhausted). The
	// default table ends where memory does.
	static bool table_full() {
		if constexpr (!o.fixed_ids) return false;
		else {
			if (!free_ids.empty() || V.size() < (uint64_t{1} << o.idW))
				return false;
			return bdd_node_table_exhausted = true;
		}
	}

	// Puts e in V, at a freed id when there is one, and returns its id
	static size_t store(const auto& e) {
		if (free_ids.empty()) {
			V.emplace_back(e);
			return V.size() - 1;
		}
		const size_t id = free_ids.back();
		free_ids.pop_back();
		V[id] = typename decltype(V)::value_type(e);
		return id;
	}

	// Frees the entries of V that no reference in roots reaches through
	// the children of the entries; the constant entries stay. The memos may
	// name a freed entry, so they are emptied. Only between units of work:
	// a reference kept anywhere but in roots may name a freed entry
	// afterwards. The new free list and unique table are built before
	// anything changes, so a failed allocation leaves the engine as it was.
	static void sweep(const std::vector<bdd_ref>& roots) {
		if (V.empty()) return;
		std::vector<bool> live(V.size());
		live[0] = true;
		std::vector<size_t> todo;
		for (bdd_ref r : roots) todo.push_back(r.idx());
		while (!todo.empty()) {
			const size_t i = todo.back();
			todo.pop_back();
			if (live[i]) continue;
			live[i] = true;
			todo.push_back(V[i].h.idx()), todo.push_back(V[i].l.idx());
		}
		size_t end = V.size();
		while (end > 1 && !live[end - 1]) --end;
		std::vector<size_t> ids;
		ids.reserve(static_cast<size_t>(std::count(live.begin(),
			live.begin() + static_cast<std::ptrdiff_t>(end), false)));
		for (size_t i = end; i-- > 1; )
			if (!live[i]) ids.push_back(i);
		decltype(Mn) mn{ V };
		for (size_t i = 0; i < end; ++i) if (live[i]) mn.emplace(V[i], i);
		Mn.swap(mn);
		free_ids.swap(ids);
		V.erase(V.begin() + static_cast<std::ptrdiff_t>(end), V.end());
		release_memos();
	}

	// Empties the memos and releases their storage, which clear() keeps.
	static void release_memos() {
		auto release = [](auto& x) { x = std::remove_cvref_t<decltype(x)>(); };
		release(and_memo), release(and_many_memo), release(xor_memo);
		release(all_memo), release(and_ex_sets), release(and_ex_memo);
		and_many_bytes = 0;
	}

	// The bytes of an entry of the node-based hash table M: its value, and
	// a word each for the link to the next entry, the cached hash, the
	// allocator's header and the bucket pointer; an entry of an ordered map
	// has a word more. Taken from the sizes of the types, which the width
	// of a reference changes.
	template <typename M>
	static constexpr uint64_t entry_bytes =
		sizeof(typename M::value_type) + 4 * sizeof(void*);

	// The bytes of the node table, its free list, its unique table and the
	// memos, as the memory limit accounts them (global_limits.h): the
	// direct-mapped memos and the unique table by their slots, which they
	// allocate whole, the maps by their entries and the operand lists the
	// n-ary conjunction memo keeps. A slot a sweep freed stays in V.
	static uint64_t table_bytes() {
		return uint64_t{ V.size() } * sizeof(V[0])
			+ uint64_t{ free_ids.size() } * sizeof(size_t)
			+ uint64_t{ Mn.bytes() }
			+ uint64_t{ and_memo.bytes() } + uint64_t{ xor_memo.bytes() }
			+ uint64_t{ all_memo.bytes() }
			+ uint64_t{ and_ex_memo.bytes() }
			+ uint64_t{ and_many_memo.size() }
				* entry_bytes<decltype(and_many_memo)> + and_many_bytes
			+ uint64_t{ and_ex_sets.size() }
				* (entry_bytes<decltype(and_ex_sets)> + sizeof(void*));
	}

	// With NODE_CAP, a universe of node_cap entries, or one its hook
	// stopped, takes no more nodes (see bdd_node_cap)
	static bool cap_reached() {
		if constexpr (o.has_node_cap()) {
			if (bdd::stopped_by_hook) return true;
			if (V.size() < bdd::node_cap) return false;
			return bdd::node_cap_reached = true;
		} else return false;
	}

	// shiftW-bit shifts hold variables below 2^shiftW; the mask of a
	// bdd_reference would turn a larger one into another variable, or
	// into the leaf marker 0 (see bdd_node_table_exhausted)
	static bool shift_full(uint_t v) {
		if (uint64_t{v} < (uint64_t{1} << o.shiftW)) return false;
		return bdd_node_table_exhausted = true;
	}

	static bdd_ref add(uint_t v, bdd_ref h, bdd_ref l) {
		// Before the h == l test: every operation builds through add, so
		// every call counts, even one that makes no node.
		if constexpr (o.has_node_cap())
			if (--bdd::poll_countdown == 0) [[unlikely]] {
				bdd::poll_countdown = bdd::stop_poll_interval;
				if (bdd::stop_hook && !bdd::stopped_by_hook)
					bdd::stopped_by_hook = bdd::stop_hook();
			}
		if (h == l) return h;
		// the limits of the command, checked before any table changes; a
		// limit ends the operation, and the memos keep only finished ones.
		// A universe with NODE_CAP stops at its hook instead, which throws
		// nothing.
		if constexpr (!o.has_node_cap()) poll_limits();
		static const bool counted =
			(add_memory_accountant(&table_bytes), true);
		(void)counted;
		if (shift_full(v)) return F;
#ifdef DEBUG
		if (!leaf(l)) assert(var_cmp(v, get(l).v));
		if (!leaf(h)) assert(var_cmp(v, get(h).v));
#endif
		bool in = false, out = false;
		if (h.id < l.id)
			std::swap(h, l), in = true;
		if (l.out) {
			h = bdd_ref::flip_out(h);
			l = bdd_ref::flip_out(l);
			out = true;
		}
		h = bdd_ref::to_shift_node(h, v);
		l = bdd_ref::to_shift_node(l, v);
		node_skeleton<bdd_ref> n(h, l);
		if (const size_t i = Mn.find(n); i != Mn.npos)
			return bdd_ref(in, out, v, i);
		if (cap_reached()) return F;
		if (table_full()) return F;
		const size_t id = store(n);
		Mn.emplace(n, id);
		return bdd_ref(in, out, v, id);
	}

	// Constant references decode to the sentinel node, so callers
	// test leaf(n) first where it matters.
	static bdd get(bdd_ref n) {
		const node_skeleton<bdd_ref>& s = V[n.idx()];
		const bdd b(n.shift, bdd_ref::to_bdd_node(s.h, n.shift),
			bdd_ref::to_bdd_node(s.l, n.shift));
		if (!n.out) return !n.in ? b : bdd(b.v, b.l, b.h);
		return !n.in ? bdd(b.v, bdd_ref::flip_out(b.h), bdd_ref::flip_out(b.l)) :
		       bdd(b.v, bdd_ref::flip_out(b.l), bdd_ref::flip_out(b.h));
	}

	// The decoded node of n, as get gives it.
	static bdd_node_t get_node(bdd_ref n) { return get(n); }

	static bdd_ref bit(int_t v) {
		// Avoid later name clash by adding any new variable to dictionary
		// TODO (HIGH) dropped error: var_dict's report -- bit() returns bdd_ref, not result<>, so a stale or corrupt id has no channel.
		var_dict(v>0?v:-v);
		const uint_t av = lit_var(v);
		return v > 0 ? add(av, T, F) : add(av, F, T);
	}

	static bdd_ref bdd_not(bdd_ref x) {
		return bdd_ref::flip_out(x);
	}

	// A split keeps the memo key and the low argument. The high argument
	// goes straight to enter. Only after it returns do we need its result.
	// A decisive high result can be stored at once, without the low call.
	template <typename R, typename Key, typename Arg>
	static R fold_branches(Arg root, const auto& enter, const auto& combine,
		const auto&... decided)
	{
		struct frame {
			Key key;
			Arg low;
			R h{};
			bool have_h = false;
		};
		return fold_on_stack<frame, R>(root, enter,
			[&](frame& f, R& res, Arg& next) {
				if (!f.have_h) {
					if ((decided(f.key, res) || ...)) return true;
					f.h = res, f.have_h = true;
					next = f.low;
					return false;
				}
				res = combine(f.key, f.h, res);
				return true;
			});
	}

	// A binary operation by Shannon expansion on the earlier top variable,
	// on a stack of its own: the expansion is one level deep per variable,
	// and a function of many distinct variables would exhaust the call
	// stack. shortcut(x, y, r, neg) answers a pair at once, setting r and
	// returning true, or returns false with x and y the operation's memo
	// key in cache, in canonical order, and neg telling whether the result
	// is the complement of the key's. Results go to cache as they are
	// finished, with the same lookups and stores as a recursion.
	static bdd_ref apply2(bdd_ref x, bdd_ref y, auto& cache,
		const auto& shortcut)
	{
		// An operand pair whose two cofactor pairs are being combined:
		// (hx, hy) for the high branch, (lx, ly) for the low one. h
		// holds the high result once have_h is set.
		struct frame {
			bdd_ref x, y, hx, hy, lx, ly, h;
			uint_t v;
			bool neg, have_h;
		};
		std::vector<frame> st;
		bdd_ref res;
		// true when the pair is answered at once, in res; otherwise a
		// frame for it is pushed
		auto enter = [&](bdd_ref a, bdd_ref b) {
			bool neg = false;
			if (shortcut(a, b, res, neg)) return true;
			const bdd na = get(a), nb = get(b);
			frame f{ a, b, {}, {}, {}, {}, {}, 0, neg, false };
			if (na.v == nb.v)
				f.v = na.v, f.hx = na.h, f.hy = nb.h,
				f.lx = na.l, f.ly = nb.l;
			else if (var_cmp(na.v, nb.v))
				f.v = na.v, f.hx = na.h, f.hy = b,
				f.lx = na.l, f.ly = b;
			else f.v = nb.v, f.hx = nb.h, f.hy = a,
				f.lx = nb.l, f.ly = a;
			st.push_back(f);
			return false;
		};
		if (enter(x, y)) return res;
		for (;;) {
			const frame& top = st.back();
			const bdd_ref a = top.have_h ? top.lx : top.hx,
				b = top.have_h ? top.ly : top.hy;
			if (!enter(a, b)) continue;
			// res answers the pair just left: finish every frame it
			// completes, or hand it to the frame waiting for its low
			// branch
			for (;;) {
				frame& f = st.back();
				if (!f.have_h) {
					f.h = res, f.have_h = true;
					break;
				}
				res = add(f.v, f.h, res);
				update_cache(f.x, f.y, res, cache);
				if (f.neg) res = bdd_not(res);
				st.pop_back();
				if (st.empty()) return res;
			}
		}
	}

	static bdd_ref bdd_and(bdd_ref x, bdd_ref y) {
		return apply2(x, y, and_memo,
			[](bdd_ref& a, bdd_ref& b, bdd_ref& r, bool&) {
				if (a == F || b == F) return r = F, true;
				if (a == T) return r = b, true;
				if (b == T) return r = a, true;
				if (negation_of(a, b)) return r = F, true;
				mk_order_canonical(a, b);
				r = a;
				return check_cache(r, b, and_memo);
			});
	}

	// Exclusive or, expanded like bdd_and. With output inverters
	// x ⊕ ¬y = ¬(x ⊕ y), so the operands' complements leave the cache key
	// and one entry serves all four sign combinations.
	static bdd_ref bdd_xor(bdd_ref x, bdd_ref y) {
		return apply2(x, y, xor_memo,
			[](bdd_ref& a, bdd_ref& b, bdd_ref& r, bool& neg) {
				if (a == F) return r = b, true;
				if (b == F) return r = a, true;
				if (a == T) return r = bdd_not(b), true;
				if (b == T) return r = bdd_not(a), true;
				if (a == b) return r = F, true;
				if (negation_of(a, b)) return r = T, true;
				if (a.out || b.out) {
					neg = a.out != b.out;
					if (a.out) a = bdd_ref::flip_out(a);
					if (b.out) b = bdd_ref::flip_out(b);
				}
				mk_order_canonical(a, b);
				r = a;
				if (!check_cache(r, b, xor_memo)) return false;
				if (neg) r = bdd_not(r);
				return true;
			});
	}

	// The top variable of a non-constant x, read without decoding x
	static uint_t top_var(bdd_ref x) {
		return x.shift;
	}

	// Normalize a conjunction operand list: sort by am_cmp, drop T
	// and duplicates; collapse to {F} on any F or complement pair
	static void am_sort(std::vector<bdd_ref>& b) {
		sort(b.begin(), b.end(), am_cmp);
		for (size_t n = 0; n < b.size();)
			if (b[n] == T)
				b.erase(b.begin() + static_cast<std::ptrdiff_t>(n));
			else if (b[n] == F) { b = {F}; return; }
			else if (!n) { ++n; continue; }
			else if (b[n] == b[n-1])
				b.erase(b.begin() + static_cast<std::ptrdiff_t>(n));
			else if (b[n] == bdd_ref::flip_out(b[n-1])) { b = {F}; return; }
			else ++n;
	}

	enum class and_step { both, zero, high, low, common };

	/* One expansion step of the n-ary conjunction: picks m, the
	 * smallest top variable among the conjuncts of v, and fills h/l
	 * with each conjunct's high/low cofactor by m (the conjunct
	 * itself when m is not its top variable). Conjuncts common to h
	 * and l are factored out into common: the caller conjoins them
	 * once and puts the result into both lists. v is expected
	 * am_sorted and free of constants.
	 *
	 * Returns:
	 * - both: neither branch resolved -- the result is
	 *      add(m, bdd_and_many(h), bdd_and_many(l))
	 * - zero: the whole conjunction is F
	 * - high: the low branch is F -- the result is
	 *      add(m, bdd_and_many(h), F)
	 * - low: the high branch is F -- the result is
	 *      add(m, F, bdd_and_many(l))
	 * - common: conjoin the factored operands before either branch
	 */
	static and_step bdd_and_many_iter(const std::vector<bdd_ref>& v,
		std::vector<bdd_ref>& h, std::vector<bdd_ref>& l,
		std::vector<bdd_ref>& common, uint_t& m)
	{
		m = top_var(v[0]);
		for (size_t i = 1; i != v.size(); ++i)
			if (!leaf(v[i])) {
				if (top_var(v[i]) < m) m = top_var(v[i]);
			} else if (v[i] == F) return and_step::zero;
		bool high_false = false, low_false = false;
		h.reserve(v.size()), l.reserve(v.size());
		for (const bdd_ref x : v) {
			if (top_var(x) != m) {
				h.push_back(x), l.push_back(x);
				continue;
			}
			const bdd b = get(x);
			if (!leaf(b.h)) h.push_back(b.h);
			else high_false = high_false || b.h == F;
			if (!leaf(b.l)) l.push_back(b.l);
			else low_false = low_false || b.l == F;
		}
		if (low_false) return high_false ? and_step::zero : and_step::high;
		am_sort(h), am_sort(l);
		high_false = high_false || (h.size() && h[0] == F);
		if (l.size() && l[0] == F) return high_false ? and_step::low : and_step::high;
		if (high_false) return and_step::low;
		set_intersection(h.begin(), h.end(), l.begin(), l.end(),
			back_inserter(common), am_cmp);
		am_sort(common);
		if (common.size() < 2) return and_step::both;
		auto shared = [&](bdd_ref a) { return hasbc(common, a, am_cmp); };
		std::erase_if(h, shared), std::erase_if(l, shared);
		h.shrink_to_fit(), l.shrink_to_fit(), common.shrink_to_fit();
		return and_step::common;
	}

	// n-ary conjunction: normalizes via am_sort, then Shannon-expands
	// on the smallest top variable via bdd_and_many_iter; results are
	// memoized per operand list of three or more in and_many_memo
	static bdd_ref bdd_and_many(std::vector<bdd_ref> v) {
		using refs = std::vector<bdd_ref>;
		struct frame {
			refs key, h, l;
			bdd_ref low = F;
			uint_t m = 0;
			and_step step = and_step::both;
		};
		auto enter = [](refs& a, bdd_ref& r, const auto& descend) {
			am_sort(a);
			if (a.empty()) return r = T, true;
			if (a.size() == 1) return r = a[0], true;
			// bdd_and memoises a pair already.
			if (a.size() == 2) return r = bdd_and(a[0], a[1]), true;
			// As in check_cache: a capped expansion would visit every path.
			if constexpr (o.has_node_cap())
				if (bdd::node_cap_reached || bdd::stopped_by_hook) return r = F, true;
			auto it = and_many_memo.find(a);
			if (it != and_many_memo.end()) return r = it->second, true;
			frame f{ std::move(a), {}, {} };
			refs first;
			f.step = bdd_and_many_iter(f.key, f.h, f.l, first, f.m);
			if (f.step == and_step::zero) return r = memo_and_many(f.key, F), true;
			// Common factors first, then low, then high. The order decides
			// the numbers the new nodes get, not the result.
			if (f.step != and_step::common)
				first = std::move(f.step == and_step::high ? f.h : f.l);
			return descend(std::move(first), std::move(f));
		};
		auto resume = [](frame& f, bdd_ref& r, refs& next) {
			if (f.step == and_step::common) {
				if (r == F) return r = memo_and_many(f.key, F), true;
				if (r != T) {
					if (!hasbc(f.h, r, am_cmp)) f.h.push_back(r), am_sort(f.h);
					if (!hasbc(f.l, r, am_cmp)) f.l.push_back(r), am_sort(f.l);
				}
				f.step = and_step::both;
				next = std::move(f.l);
				return false;
			}
			if (f.step == and_step::both) {
				f.low = r;
				f.step = and_step::high;
				next = std::move(f.h);
				return false;
			}
			DBG(assert(f.step == and_step::low || f.step == and_step::high);)
			if (f.step == and_step::low) f.low = r, r = F;
			r = memo_and_many(f.key, add(f.m, r, f.low));
			return true;
		};
		return fold_on_stack<frame, bdd_ref>(std::move(v), enter, resume);
	}

	// Record r as the conjunction of v (no write while memos_off) and
	// return r
	static bdd_ref memo_and_many(const std::vector<bdd_ref>& v, bdd_ref r) {
		if (!memos_off() && and_many_memo.emplace(v, r).second)
			and_many_bytes += uint64_t{ v.capacity() } * sizeof(bdd_ref);
		return r;
	}

	static bdd_ref bdd_or(bdd_ref x, bdd_ref y) {
		return bdd_ref::flip_out(
			bdd_and(bdd_ref::flip_out(x), bdd_ref::flip_out(y)));
	}

	// Existential quantification follows from all() by De Morgan.
	static bdd_ref ex(bdd_ref x, uint_t v) {
		return bdd_ref::flip_out(all(bdd_ref::flip_out(x), v));
	}

	// Universal quantification conjoins the branches at v. The stack
	// holds one frame per variable above v.
	static bdd_ref all(bdd_ref x, uint_t v) {
		// A node above v waiting for the results of its two branches
		struct frame {
			bdd_ref x, hx, lx, h;
			uint_t v;
			bool have_h;
		};
		std::vector<frame> st;
		bdd_ref res;
		// true when a is answered at once, in res; otherwise a frame
		// for it is pushed
		auto enter = [&](bdd_ref a) {
			res = a;
			if (check_cache(res, v, all_memo)) return true;
			if (leaf(a)) return res = a, true;
			const bdd na = get(a);
			if (var_cmp(na.v, v)) {
				st.push_back({ a, na.h, na.l, {}, na.v, false });
				return false;
			}
			if (var_cmp(v, na.v)) res = a;
			else res = bdd_and(na.h, na.l);
			update_cache(a, v, res, all_memo);
			return true;
		};
		if (enter(x)) return res;
		for (;;) {
			const frame& top = st.back();
			if (!enter(top.have_h ? top.lx : top.hx)) continue;
			for (;;) {
				frame& f = st.back();
				if (!f.have_h) {
					f.h = res, f.have_h = true;
					break;
				}
				res = add(f.v, f.h, res);
				update_cache(f.x, v, res, all_memo);
				st.pop_back();
				if (st.empty()) return res;
			}
		}
	}

	// At a variable being eliminated the high result may decide both
	// branches. Store that result just as we store a completed pair.
	template <typename Key, typename Arg>
	static bdd_ref fold_quantified(Arg root, bool universal,
		const auto& enter, const auto& store_result)
	{
		struct split { Key key; uint_t v; bool eliminate; };
		return fold_branches<bdd_ref, split>(root, enter,
			[&](const split& s, bdd_ref h, bdd_ref l) {
				const bdd_ref r = !s.eliminate ? add(s.v, h, l)
					: universal ? bdd_and(h, l) : bdd_or(h, l);
				store_result(s.key, s.v, r);
				return r;
			},
			[&](const split& s, bdd_ref h) {
				if (!s.eliminate || h != (universal ? F : T)) return false;
				store_result(s.key, s.v, h);
				return true;
			});
	}

	// Universal (or existential) quantification of every variable in vs in
	// one pass; one variable at a time would rebuild everything above each
	// variable again
	static bdd_ref quantify(bdd_ref x, std::vector<uint_t> vs, bool universal) {
		std::sort(vs.begin(), vs.end(), var_cmp);
		std::unordered_map<bdd_ref, bdd_ref> memo;
		return quantify(x, std::span<const uint_t>(vs), universal, memo);
	}

	// vs is sorted in the BDD order. The memo is keyed by x alone: the
	// variables of vs left to quantify below x follow from x's top variable
	static bdd_ref quantify(bdd_ref x, std::span<const uint_t> vs,
		bool universal, std::unordered_map<bdd_ref, bdd_ref>& memo)
	{
		struct arg { bdd_ref a; std::span<const uint_t> rest; };
		auto enter = [&](arg p, bdd_ref& r, const auto& descend) {
			auto& [a, rest] = p;
			if (leaf(a)) return r = a, true;
			const uint_t v = top_var(a);
			rest = rest.subspan(static_cast<size_t>(std::lower_bound(
				rest.begin(), rest.end(), v, var_cmp) - rest.begin()));
			if (rest.empty()) return r = a, true;
			if (auto it = memo.find(a); it != memo.end()) return r = it->second, true;
			const bool eliminate = rest.front() == v;
			if (eliminate) rest = rest.subspan(1);
			const bdd n = get(a);
			return descend({ n.h, rest }, { { a, v, eliminate }, { n.l, rest } });
		};
		return fold_quantified<bdd_ref>(arg{ x, vs }, universal, enter,
			[&](bdd_ref a, uint_t, bdd_ref r) { memo.emplace(a, r); });
	}

	// The relational product ∃vs (x ∧ y), which never builds x ∧ y
	static bdd_ref and_exists(bdd_ref x, bdd_ref y, std::vector<uint_t> vs) {
		std::sort(vs.begin(), vs.end(), var_cmp);
		vs.erase(std::unique(vs.begin(), vs.end()), vs.end());
		and_ex_call c{ std::move(vs), {} };
		return and_exists(x, y, 0, c);
	}

	// One call's variables, sorted in the BDD order, and the numbers of
	// their suffixes rebased to a level, as check_cache rebases a pair
	// to its top: shifted copies of one product share a memo entry.
	struct and_ex_call {
		std::vector<uint_t> vs;
		std::unordered_map<uint64_t, uint_t> ids;

		// The number of vs from position at on, rebased to level d.
		uint_t id(size_t at, uint_t d) {
			const auto [it, fresh] = ids.try_emplace(
				uint64_t{ at } << 32 | d, 0);
			if (!fresh) return it->second;
			std::vector<uint_t> rel;
			for (size_t i = at; i < vs.size(); ++i)
				rel.push_back(vs[i] - (d - 1));
			return it->second = and_ex_sets.try_emplace(std::move(rel),
				static_cast<uint_t>(and_ex_sets.size())).first->second;
		}
	};

	// The variables of c.vs from position at on are those left to
	// quantify; as in quantify, the operands' top variable tells which
	// of them still lie below.
	static bdd_ref and_exists(bdd_ref x, bdd_ref y, size_t at,
		and_ex_call& c)
	{
		using key = std::pair<std::array<bdd_ref, 2>, uint_t>;
		struct arg { bdd_ref a, b; size_t pos; };
		auto enter = [&](arg p, bdd_ref& r, const auto& descend) {
			auto& [a, b, pos] = p;
			if (a == F || b == F || negation_of(a, b)) return r = F, true;
			if (a == T || a == b) a = b, b = T;
			if (a == T) return r = T, true;
			const uint_t m = b == T || var_cmp(top_var(a), top_var(b))
				? top_var(a) : top_var(b);
			pos = static_cast<size_t>(std::lower_bound(c.vs.begin() +
				static_cast<std::ptrdiff_t>(pos), c.vs.end(), m, var_cmp)
				- c.vs.begin());
			if (pos == c.vs.size()) return r = bdd_and(a, b), true;
			if (memos_off()) return r = F, true;
			std::array<bdd_ref, 2> pair{ bdd_ref::to_shift_node(a, m),
				bdd_ref::to_shift_node(b, m) };
			mk_order_canonical(pair[0], pair[1]);
			const key k{ pair, c.id(pos, m) };
			if (auto it = and_ex_memo.find(k); it != and_ex_memo.end())
				return r = bdd_ref::to_bdd_node(it->second, m), true;
			const bool eliminate = c.vs[pos] == m;
			if (eliminate) ++pos;
			auto cofactors = [m](bdd_ref z) {
				if (leaf(z) || top_var(z) != m) return bdd_node_t(m, z, z);
				return get_node(z);
			};
			const auto na = cofactors(a), nb = cofactors(b);
			return descend({ na.h, nb.h, pos },
				{ { k, m, eliminate }, { na.l, nb.l, pos } });
		};
		return fold_quantified<key>(arg{ x, y, at }, false, enter,
			[](const key& k, uint_t m, bdd_ref r) {
				if (!memos_off()) and_ex_memo.emplace(k, bdd_ref::to_shift_node(r, m));
			});
	}

	// The only leaves are T and F: x has no F leaf exactly when x is
	// T, and no T leaf exactly when x is F
	static Bool get_uelim(bdd_ref x) { return Bool(x == T); }

	static Bool get_eelim(bdd_ref x) { return Bool(x != F); }

	static bdd_ref subst(bdd_ref x, uint_t v, bdd_ref with) {
		return ite(with, sub1(x, v), sub0(x, v));
	}

	// Restrict v := 0 (the low cofactor) and v := 1 (the high one)
	static bdd_ref sub0(bdd_ref x, uint_t v) { return cofactor(x, v, false); }
	static bdd_ref sub1(bdd_ref x, uint_t v) { return cofactor(x, v, true); }

	// The cofactor of x by v := high, each node of x once
	static bdd_ref cofactor(bdd_ref x, uint_t v, bool high) {
		std::unordered_map<bdd_ref, bdd_ref> memo;
		return fold_dag<bdd_ref>(x,
			[&](bdd_ref y, bdd_ref& out) {
				if (leaf(y)) return out = y, true;
				const bdd_node_t n = get_node(y);
				if (var_cmp(n.v, v)) {
					auto it = memo.find(y);
					if (it == memo.end()) return false;
					return out = it->second, true;
				}
				if (var_cmp(v, n.v)) return out = y, true;
				return out = high ? n.h : n.l, true;
			},
			[&](bdd_ref y, const bdd_node_t& n, bdd_ref h,
				bdd_ref l)
			{
				return memo.emplace(y, add(n.v, h, l))
					.first->second;
			});
	}

	// Folds the DAG under root bottom-up, each child before its parent,
	// the high child first, on a stack of its own: a node chain is as
	// deep as the BDD has variables, which the call stack cannot take.
	// immediate(y, out) answers a node at once (a leaf, a memo hit) by
	// setting out and returning true, or returns false to have its
	// children folded; combine(y, n, h, l) then builds the result of the
	// node y, decoded as n, from the results of its children.
	template <typename R>
	static R fold_dag(bdd_ref root, const auto& immediate,
		const auto& combine)
	{
		struct frame {
			bdd_ref x;
			bdd_node_t n;
			R h;
			bool have_h;
		};
		std::vector<frame> st;
		R res{};
		auto enter = [&](bdd_ref y) {
			if (immediate(y, res)) return true;
			st.push_back({ y, get_node(y), R{}, false });
			return false;
		};
		if (enter(root)) return res;
		for (;;) {
			const frame& top = st.back();
			if (!enter(top.have_h ? top.n.l : top.n.h)) continue;
			for (;;) {
				frame& f = st.back();
				if (!f.have_h) {
					f.h = res, f.have_h = true;
					break;
				}
				res = combine(f.x, f.n, f.h, res);
				st.pop_back();
				if (st.empty()) return res;
			}
		}
	}

	// Enumerate the DNF of x: for every path to T, call f with the path's
	// literals (+var for the high branch, -var for the low). Stops and
	// returns false as soon as f does; v is the caller-supplied (normally
	// empty) path accumulator
	static bool dnf(bdd_ref x, std::vector<int_t>& v,
		std::function<bool(const std::pair<Bool, std::vector<int_t>>&)>
									f)
	{
		// A node on the current path: stage 0 is before its high branch,
		// 1 before its low branch. The path is as long as the BDD has
		// variables, more than the call stack takes.
		struct frame {
			uint_t v;
			bdd_ref h, l;
			int stage;
		};
		std::vector<frame> st;
		// false when f stopped the enumeration
		auto visit = [&](bdd_ref y) {
			if (y == F) return true;
			if (y == T) return f({Bool(true), v});
			const bdd_node_t n = get_node(y);
			// Literal indices are non-negative; the sign carries the
			// polarity.
			v.push_back(signed_lit(n.v, false));
			st.push_back({ n.v, n.h, n.l, 0 });
			return true;
		};
		if (!visit(x)) return false;
		while (!st.empty()) {
			frame& top = st.back();
			if (top.stage == 0) {
				top.stage = 1;
				const bdd_ref h = top.h;
				if (!visit(h)) return false;
			} else if (top.stage == 1) {
				top.stage = 2;
				v.back() = signed_lit(top.v, true);
				const bdd_ref l = top.l;
				if (!visit(l)) return false;
			} else {
				v.pop_back();
				st.pop_back();
			}
		}
		return true;
	}

	// The number of DNF clauses of x (its paths to T), counted once per
	// node, not per path; saturates at cap. The walk runs on a stack of its
	// own (fold_dag): the BDD may be as deep as it has variables.
	static size_t dnf_clauses(bdd_ref x, size_t cap,
		std::map<bdd_ref, size_t>& memo)
	{
		return fold_dag<size_t>(x,
			[&](bdd_ref y, size_t& out) {
				if (leaf(y)) return out = size_t{ y == T }, true;
				auto it = memo.find(y);
				if (it == memo.end()) return false;
				return out = it->second, true;
			},
			[&](bdd_ref y, const bdd_node_t&, size_t h, size_t l) {
				const size_t c = h >= cap ? cap
					: std::min(cap, h + l);
				return memo.emplace(y, c).first->second;
			});
	}

	// Print x in Shannon form, `v (H) | v' (L)`, as `v ^ (L)` where H is
	// the complement of L: the parity of n variables prints in n terms,
	// where its DNF has 2^(n-1) clauses. name gives a variable's text.
	// split gives the variable at which a function is taken apart and its
	// two halves: its own node, or another order's.
	// The text writes a shared node out at each of its places, so the limits
	// of the command are asked as it grows. It runs on a stack of its own:
	// the text nests as deep as the BDD has variables.
	static void print_factored(std::ostream& os, bdd_ref x,
		const auto& name, const auto& split)
	{
		// What is left to print: a node, a node in parentheses (the
		// opening one not yet printed), a closing parenthesis, or text
		struct item {
			enum { node, open, close, text } kind;
			bdd_ref x;
			std::string s;
		};
		std::vector<item> st;
		// a leaf prints bare, any other node in parentheses
		auto sub = [&](bdd_ref y) {
			st.push_back({ leaf(y) ? item::node : item::open, y, {} });
		};
		st.push_back({ item::node, x, {} });
		while (!st.empty()) {
			const item it = std::move(st.back());
			st.pop_back();
			if (it.kind == item::text) { os << it.s; continue; }
			if (it.kind == item::close) { os << ')'; continue; }
			if (it.kind == item::open) {
				os << '(';
				st.push_back({ item::close, {}, {} });
			}
			const bdd_ref y = it.x;
			if (leaf(y)) {
				os << (y == T ? '1' : '0');
				continue;
			}
			poll_limits();
			if (!os) return; // it has no room for the rest
			const bdd_node_t n = split(y);
			const std::string v = name(n.v);
			if (negation_of(n.h, n.l)) {
				if (n.l == F) os << v;
				else if (n.l == T) os << v << '\'';
				else os << v << " ^ ", sub(n.l);
			} else if (n.l == F) {
				if (n.h == T) os << v;
				else os << v << ' ', sub(n.h);
			} else if (n.h == F) {
				if (n.l == T) os << v << '\'';
				else os << v << "' ", sub(n.l);
			} else if (n.h == T) os << v << " | ", sub(n.l);
			else if (n.l == T) os << v << "' | ", sub(n.h);
			else {
				os << v << ' ';
				sub(n.l);
				st.push_back({ item::text, {}, " | " + v + "' " });
				sub(n.h);
			}
		}
	}

	// Number the subfunctions of x, each once and children first: f gets
	// a node's variable and the numbers of its cofactors (-1 for F, -2 for
	// T). Returns the number of x
	static long number_nodes(bdd_ref x, std::map<bdd_ref, long>& ids,
		const auto& f)
	{
		return fold_dag<long>(x,
			[&](bdd_ref y, long& out) {
				if (leaf(y)) return out = y == T ? -2 : -1, true;
				auto it = ids.find(y);
				if (it == ids.end()) return false;
				return out = it->second, true;
			},
			[&](bdd_ref y, const bdd_node_t& n, long h, long l) {
				const long id = static_cast<long>(ids.size());
				f(n.v, h, l);
				ids.emplace(y, id);
				return id;
			});
	}

	// The support of x, level by level in the BDD order: a level's nodes
	// are deduplicated once, and every node is read, since two nodes of one
	// variable can reach different variables below.
	static void get_vars(bdd_ref x, std::set<int_t>& s) {
		std::map<uint_t, std::vector<bdd_ref>, bool (*)(uint_t, uint_t)>
			levels(var_cmp);
		auto push = [&levels](bdd_ref y) {
			// Inverters change no variable.
			if (leaf(y)) return;
			bdd_ref z = y;
			z.in = 0, z.out = 0;
			levels[top_var(y)].push_back(z);
		};
		push(x);
		while (!levels.empty()) {
			auto level = levels.extract(levels.begin());
			std::vector<bdd_ref>& ys = level.mapped();
			std::ranges::sort(ys);
			ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
			// Variable indices are non-negative.
			s.insert(signed_lit(level.key(), false));
			for (const bdd_ref y : ys) {
				const bdd n = get(y);
				push(n.h), push(n.l);
			}
		}
	}

	static bdd_ref ite(bdd_ref x, bdd_ref y, bdd_ref z) {
		return bdd_or(bdd_and(x, y), bdd_and(bdd_not(x),z));
	}

	// Witness zero for Bool: walks a path from x to the F leaf,
	// preferring the low branch (assign false) and taking the high
	// branch (assign true) only when the low child is T. A reduced
	// node has distinct children, so a child other than T always
	// exists and every function other than T reaches F. The
	// assignment in m is partial: the variables off the path are
	// free. x == T has no zero witness and is an error.
	static result<bool> get_one_zero(bdd_ref x, std::map<int_t, Bool>& m) {
		result<bool> r;
		if (x == T)
			return r.with_assert_check_error(code::invalid_argument,
				"a constantly-one function has no zero witness");
		m.clear();
		while (!leaf(x)) {
			const bdd_node_t& n = get(x);
			const bool high = n.l == T;
			m.emplace(static_cast<int_t>(n.v), high);
			x = high ? n.h : n.l;
		}
		DBG(assert(x == F);)
		return r.with_assert_check_value(true);
	}

	// Simultaneously substitute the mapped functions for the mapped
	// variables, bottom-up, each node of x once; variables absent from m
	// are kept
	static bdd_ref compose(bdd_ref x, const std::map<int_t, bdd_ref>& m) {
		std::unordered_map<bdd_ref, bdd_ref> memo;
		return fold_dag<bdd_ref>(x,
			[&](bdd_ref y, bdd_ref& out) {
				if (leaf(y)) return out = y, true;
				auto it = memo.find(y);
				if (it == memo.end()) return false;
				return out = it->second, true;
			},
			[&](bdd_ref y, const bdd_node_t& n, bdd_ref a,
				bdd_ref b)
			{
				bdd_ref r;
				if (auto it = m.find(static_cast<int_t>(n.v));
					it == m.end())
					r = ite(add(n.v, T, F), a, b);
				else r = ite(it->second, a, b);
				return memo.emplace(y, r).first->second;
			});
	}

	// Follow the branches m selects down to a leaf; m must include
	// every variable on that path, otherwise use compose()
	static Bool eval(bdd_ref x, const std::map<int_t, Bool>& m) {
		while (!leaf(x)) {
			const bdd_node_t n = get(x);
			// at() throws for a missing variable, in a release build
			// too, where an assert is compiled out
			x = m.at(static_cast<int_t>(n.v)) == true ? n.h : n.l;
		}
		return Bool(x == T);
	}
};

template<bdd_options o>
bool
(*bdd<Bool, o>::am_cmp)(const bdd_ref &, const bdd_ref &) = [](const bdd_ref &x,
							       const bdd_ref &y)
{
	// A strict order that agrees with ==, or set_intersection merges distinct
	// references.
	if (x.id != y.id) return x.id < y.id;
	if (x.shift != y.shift) return x.shift < y.shift;
	if (x.in != y.in) return x.in < y.in;
	return x.out && !y.out;
};

} // namespace idni::tau_lang

#undef neg_to_odd
#undef hash_pair
#undef hash_tri
#undef hash_upair
#undef hash_utri

#endif // __IDNI__TAU__BACKENDS__BDDS__BABDD_H__
