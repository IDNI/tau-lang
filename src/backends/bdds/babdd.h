// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BACKENDS__BDDS__BABDD_H__
#define __IDNI__TAU__BACKENDS__BDDS__BABDD_H__

#include <vector>
#include <map>
#include <set>
#include <unordered_map>
#include <array>
#include <variant>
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

/* Functionality options for bdd library
 * - use of input inverters
 * - use of output inverters
 * - use of variable shifters
 * - use of the descending variable order
 * - a cap on the universe's size (Bool universe only), see node_cap
 */
enum bdd_params {
	/// input inverters (child swap in the reference)
	INV_IN = (1u << 0),
	/// output inverters (complement in the reference)
	INV_OUT = (1u << 1),
	/// variable shifters (variable-free skeletons)
	VARSHIFT = (1u << 2),
	/// descending variable order
	INV_ORDER = (1u << 3),
	NODE_CAP = (1u << 4)
};

/* Options for bdd instantiation. The class handles dependencies and restrictions
 * between parameters. Create by static functions bdd_options::create.
 */
template<uint8_t params = INV_IN | INV_OUT | VARSHIFT>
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
	/// @p shiftWidth (ignored, set to 0, without VARSHIFT); the widths
	/// must sum to at most 62.
	constexpr static bdd_options
	create(const auto idWidth, const auto shiftWidth) {
		if constexpr (params & VARSHIFT) {
			DBG(assert(idWidth + shiftWidth <= 62));
			return bdd_options(idWidth, shiftWidth, true);
		} else {
			DBG(assert(idWidth <= 62));
			return bdd_options(idWidth, 0, true);
		}
	}

	/// @brief Default options: ids of id_bits() bits, which no table
	/// reaches before memory ends, and with VARSHIFT a shift that holds
	/// every variable add() accepts; idW is the size, in bits, past which
	/// collect sweeps the table.
	constexpr static bdd_options create() {
		if constexpr (params & VARSHIFT)
			return bdd_options(18, std::numeric_limits<uint_t>::digits);
		else return bdd_options(18, 0);
	}

	/// True iff variable shifters are enabled.
	constexpr bool has_varshift() const {
		return (params & static_cast<uint8_t>(VARSHIFT)) != 0;
	}
	/// True iff input inverters are enabled.
	constexpr bool has_inv_in() const {
		return (params & static_cast<uint8_t>(INV_IN)) != 0;
	}
	/// True iff output inverters are enabled.
	constexpr bool has_inv_out() const {
		return (params & static_cast<uint8_t>(INV_OUT)) != 0;
	}
	/// True iff the variable order is descending.
	constexpr bool has_inv_order() const {
		return (params & static_cast<uint8_t>(INV_ORDER)) != 0;
	}
	constexpr bool has_node_cap() const {
		return (params & static_cast<uint8_t>(NODE_CAP)) != 0;
	}
};

/* Defines the reference type to reference a bdd_node in the bdd universe.
 *
 * Packed encoding (primary template, SHIFTED == true):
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
 * Relative encoding (v = parent variable, a = absolute variable):
 * - INV_ORDER (descending order): relative = v + 1 - a; the map is its
 *   own inverse, so to_shift_node and to_bdd_node use the same formula.
 * - otherwise (ascending order):  relative = a - (v - 1).
 */
template<bool SHIFTED, bool INV_ORDER, int_t ID_WIDTH, int_t SHIFT_WIDTH>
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

	// Toggle the input inverter (denotes the child-swapped node)
	static bdd_reference flip_in(const bdd_reference x) {
		return bdd_reference(x.in ? 0 : 1, x.out, x.shift, x.id);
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
		if constexpr (INV_ORDER)
			return bdd_reference(x.in, x.out, v + 1 - x.shift, x.id);
		else return bdd_reference(x.in, x.out, x.shift - (v - 1), x.id);
	}

	// Inverse of to_shift_node: restore a parent-relative child
	// reference to absolute variable numbering, v being the parent's
	// variable; used when decoding a stored skeleton.
	static bdd_reference to_bdd_node(const bdd_reference x, ref_type v) {
		if(x.shift == 0) return x;
		if constexpr (INV_ORDER)
			return bdd_reference(x.in, x.out, v - x.shift + 1, x.id);
		else return bdd_reference(x.in, x.out, x.shift + (v - 1), x.id);
	}

	// Rebase x relative to reference level s (the topmost variable
	// involved in a cached operation) for use as a cache key, so one
	// cache entry serves every uniformly shifted instance. INV_ORDER
	// only; requires s >= x.shift.
	static bdd_reference to_cache_node(const bdd_reference x, ref_type s) {
		static_assert(INV_ORDER);
		if (x.shift == 0) return x;
		DBG(assert(s >= x.shift));
		return bdd_reference(x.in, x.out, s + 1 - x.shift, x.id);
	}

	// Inverse of to_cache_node: rebase a cached result back to the
	// query's reference level s. INV_ORDER only.
	static bdd_reference from_cache_node(const bdd_reference x, ref_type s) {
		static_assert(INV_ORDER);
		if (x.shift == 0) return x;
		return bdd_reference(x.in, x.out, s - x.shift + 1, x.id);
	}

	/// 64-bit hash of every field of @p x, identical on every platform.
	static std::uint64_t hash(const bdd_reference x) {
		std::uint64_t seed = 0;
		hash_combine(seed, std::uint64_t{x.id} ^ (x.in ? grcprime : 0));
		hash_combine(seed, std::uint64_t{x.shift} ^ (x.out ? grcprime : 0));
		return seed;
	}
};

/* Specialization for SHIFTED == false (no variable shifters): a
 * reference is just the universe index plus the input/output inverter
 * bits; nodes carry their variable themselves, so there is no shift
 * field and no rebasing arithmetic.
 */
template<bool INV_ORDER, int_t ID_WIDTH, int_t SHIFT_WIDTH>
struct bdd_reference<false, INV_ORDER, ID_WIDTH, SHIFT_WIDTH> {
	typedef std::conditional<ID_WIDTH <= 30,
					uint32_t, uint64_t>::type ref_type;
	ref_type in: 1 = 0;
	ref_type out: 1 = 0;
	ref_type id: ID_WIDTH = 0;

	// The masks make each bitfield store visibly fit its width. in/out are
	// 0/1 inverter flags, table_full() keeps an id below 2^ID_WIDTH, and the
	// asserts flag a value that does not fit.
	static constexpr ref_type flag_mask = 1;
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

	// id indexes the universe vector V, as with shifters.
	size_t idx() const {
		DBG(assert(id <= static_cast<ref_type>(
			std::numeric_limits<size_t>::max())));
		return static_cast<size_t>(id);
	}

	bool operator==(const bdd_reference x) const {
		return in == x.in && out == x.out && id == x.id;
	}

	/// Lexicographic order on (in, out, id).
	auto operator<=>(const bdd_reference x) const {
		if (in != x.in) return (int)in <=> (int)x.in;
		if (out != x.out) return (int)out <=> (int)x.out;
		return (long long)id <=> (long long)x.id;
	}

	// Toggle the input inverter (denotes the child-swapped node)
	static bdd_reference flip_in(const bdd_reference x) {
		return bdd_reference(x.in == 1 ? 0 : 1, x.out, x.id);
	}

	// Toggle the output inverter (denotes the complement function)
	static bdd_reference flip_out(const bdd_reference x) {
		return bdd_reference(x.in, x.out == 1 ? 0 : 1, x.id);
	}

	/// 64-bit hash of every field of @p x, identical on every platform.
	static std::uint64_t hash(const bdd_reference x) {
		return std::uint64_t{x.id} ^ (x.in ? grcprime : 0)
			^ (x.out ? grcprime >> 1 : 0);
	}
};

/* A BDD decision node: variable v with high child h (taken when v is
 * true) and low child l (v false). R is the reference type. Stored
 * directly in the universe when shifters are off; with shifters it is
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

/* This class represents a bdd_node in case variable shifters are used
 * R is the reference type for the high and low pointer
 */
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

template<bool S, bool O, idni::tau_lang::int_t IW, idni::tau_lang::int_t SW>
struct hash<array<idni::tau_lang::bdd_reference<S, O, IW, SW>, 2>> {
	size_t operator()(const auto& a) const {
		return static_cast<size_t>(idni::tau_lang::hash_upair(
			(idni::tau_lang::bdd_reference<S, O, IW, SW>::hash(a[0])),
			(idni::tau_lang::bdd_reference<S, O, IW, SW>::hash(a[1]))));
	}
};

template<bool S, bool O, idni::tau_lang::int_t IW, idni::tau_lang::int_t SW>
struct hash<idni::tau_lang::bdd_reference<S, O, IW, SW>> {
	size_t operator()(const auto& a) const {
		return static_cast<size_t>(
			idni::tau_lang::bdd_reference<S, O, IW, SW>::hash(a));
	}
};

template<bool S, bool O, idni::tau_lang::int_t IW, idni::tau_lang::int_t SW>
struct hash<pair<idni::tau_lang::bdd_reference<S, O, IW, SW>, idni::tau_lang::uint_t>> {
	size_t operator()(const auto& p) const {
		return static_cast<size_t>(idni::tau_lang::hash_upair(
			(hash<idni::tau_lang::bdd_reference<S, O, IW, SW>>{}(p.first)),
			p.second));
	}
};

template<bool S, bool O, idni::tau_lang::int_t IW, idni::tau_lang::int_t SW>
struct hash<pair<array<idni::tau_lang::bdd_reference<S, O, IW, SW>, 2>,
	idni::tau_lang::uint_t>>
{
	size_t operator()(const auto& p) const {
		return static_cast<size_t>(idni::tau_lang::hash_upair(
			(hash<array<idni::tau_lang::bdd_reference<S, O, IW, SW>, 2>>{}(
				p.first)), p.second));
	}
};

} // namespace std

namespace idni::tau_lang {

// Constants of a base algebra B; overloaded for shared-pointer handle
// types in bdd_handle.h.
template<typename B> B get_zero() { return B::zero(); }
template<typename B> B get_one() { return B::one(); }

/* The BDD engine over base Boolean algebra B: a hash-consed,
 * multi-terminal BDD whose leaves are elements of B (not just 0/1), so
 * a bdd value is either a decision node or a constant of B. The
 * two-element algebra Bool has its own engine, bdd<Bool, o> below.
 *
 * Ownership/interning model: all state is static per (B, o)
 * instantiation. V is the universe owning every node (as a
 * variable-free node_skeleton) and every interned leaf constant; Mn
 * and Mb map nodes and constants back to their V index so
 * structurally equal bdds are stored exactly once. A node stays until a
 * sweep, run between units of work, finds no
 * handle that reaches it; its id is then reused before V grows. All
 * functions are denoted by lightweight bdd_ref values
 * (index + inverter bits + shift, see bdd_reference); T and F are the
 * canonical constants. bdd_init seeds the universe and must run before
 * the engine is used.
 *
 * Operation results are memoized in the *_memo caches; cache keys are
 * shift-normalized (see check_cache) so entries are shared between
 * uniformly shifted instances of the same structure.
 */
template<typename B, bdd_options o = bdd_options<>::create()>
struct bdd : std::variant<bdd_node<bdd_reference<o.has_varshift(), o.has_inv_order(), o.id_bits(), o.shiftW>>, B> {
	using bdd_ref = bdd_reference<o.has_varshift(), o.has_inv_order(), o.id_bits(), o.shiftW>;
	typedef bdd_node<bdd_ref> bdd_node_t;
	typedef std::variant<bdd_node_t, B> base;
	static_assert(o.has_inv_in() && o.has_inv_out() && o.has_varshift()
		&& !o.has_inv_order() && !o.has_node_cap(),
		"the other option sets are implemented for Bool only");

	// The entry of the bdd universe: a node skeleton or a leaf constant
	struct bdd_skeleton : std::variant<node_skeleton<bdd_ref>, B> {
		using base = std::variant<node_skeleton<bdd_ref>, B>;
		bdd_skeleton(bdd_ref h, bdd_ref l) : base(node_skeleton<bdd_ref>(h, l)) {}
		explicit bdd_skeleton(const auto& n) : base(n) {}

		bool leaf() const { return holds_alternative<B>(*this); }
	};

	/// Decision node (v ? h : l); not interned, see add().
	bdd(uint_t v, bdd_ref h, bdd_ref l) : base(bdd_node_t(v, h, l)) {}
	/// Value holding @p n, a bdd_node_t or a constant of B.
	explicit bdd(const auto& n) : base(n) {}

	// true iff this value / the referenced entry is a leaf constant
	bool leaf() const { return holds_alternative<B>(*this); }
	static bool leaf(bdd_ref n) { return holds_alternative<B>(V[n.idx()]); }
	// Variable-order comparator: var_cmp(a, b) is true when a comes
	// strictly before b in the (ascending) BDD order
	static bool var_cmp(uint_t vl, uint_t vr) { return vl < vr; }

	// The node universe: owns every node and interned leaf constant
	inline static std::vector<bdd_skeleton> V;
	// Interning map: node -> its index in V
	inline static std::unordered_map<node_skeleton<bdd_ref>, size_t> Mn;
	// Interning map: leaf constant of B -> its index in V
	inline static std::map<B, size_t> Mb;
	// The entries of V a sweep freed, reused before V grows; the smallest
	// id is at the back
	inline static std::vector<size_t> free_ids;
	// Canonical references to the constants one and zero
	inline static bdd_ref T, F;

	// Caches for bdd operations
	inline static std::unordered_map<std::array<bdd_ref,2>, bdd_ref> and_memo;
	inline static std::unordered_map<std::pair<bdd_ref, uint_t>, bdd_ref> all_memo;

	/* Memo lookup/store with shift-normalized keys.
	 *
	 * Structurally equal bdds rooted at different variables share
	 * one skeleton and differ only in the shift fields, and the
	 * operations below commute with a uniform variable shift. Keys
	 * (operands, and for all the quantified variable) are therefore
	 * rebased so the topmost variable of the operation becomes
	 * canonical, letting a single cache entry serve every shifted
	 * instance; the cached result is stored rebased the same way and
	 * is rebased back to the query's level on a hit. Variants: (x, v)
	 * rebases by x's own top variable and also rebases the quantified
	 * variable v; (x, y) rebases both operands by their common
	 * reference level d (pair_level), so only the operands' relative
	 * offset is keyed.
	 * check_cache returns true on a hit and replaces x with the
	 * (rebased) cached result.
	 */
	// The level a pair of operands is keyed at: their first variable, at
	// least 1. A leaf has shift 0, and rebasing by 0 would move a node at
	// the last variable of the shift field onto the leaf marker 0; rebasing
	// by 1 moves nothing.
	static auto pair_level(bdd_ref x, bdd_ref y) {
		return std::max<typename bdd_ref::ref_type>(1,
			std::min<typename bdd_ref::ref_type>(x.shift, y.shift));
	}

	// With a full table every memoized operation answers F at once: the
	// result is unknown anyway, and without memo writes the recursion
	// would otherwise not be bounded by the memos.
	static bool check_cache(bdd_ref& x, bdd_ref y, const auto& cache) {
		if (bdd_node_table_exhausted) return x = F, true;
		const auto d = pair_level(x, y);
		if (auto it = cache.find({bdd_ref::to_shift_node(x, d),
					  bdd_ref::to_shift_node(y, d)});
			it != cache.end()) {
			x = bdd_ref::to_bdd_node(it->second, d);
			return true;
		} else return false;
	}

	static bool check_cache(bdd_ref& x, uint_t v, const auto& cache){
		if (bdd_node_table_exhausted) return x = F, true;
		if (auto it = cache.find(
				{bdd_ref::to_shift_node(x, x.shift),
				 v - (x.shift - 1)}); it != cache.end()) {
			x = bdd_ref::to_bdd_node(it->second, x.shift);
			return true;
		} else return false;
	}

	// Store result r under the key check_cache looks up for the same
	// operands, rebased the same way; no write while the node table is
	// exhausted.
	static void update_cache(bdd_ref x, uint_t v, bdd_ref r, auto& cache) {
		if (bdd_node_table_exhausted) return;
		cache.emplace(std::pair<bdd_ref, uint_t>{
				      bdd_ref::to_shift_node(x, x.shift),
				      v - (x.shift - 1)},
			      bdd_ref::to_shift_node(r, x.shift));
	}

	static void update_cache(bdd_ref x, bdd_ref y, bdd_ref r, auto &cache) {
		if (bdd_node_table_exhausted) return;
		const auto d = pair_level(x, y);
		cache.emplace(std::array<bdd_ref, 2>{
				      bdd_ref::to_shift_node(x, d),
				      bdd_ref::to_shift_node(y, d)},
			      bdd_ref::to_shift_node(r, d));
	}

	// Canonicalize operand order of a commutative operation (sort by
	// id, then shift) so both argument orders hit one cache entry
	static void mk_order_canonical(bdd_ref& x, bdd_ref& y) {
		if (x.id == y.id && x.shift > y.shift) std::swap(x, y);
		if(x.id > y.id) std::swap(x,y);
	}

	// True iff y is x with the output inverter toggled, i.e. its
	// complement
	static bool negation_of(bdd_ref x, bdd_ref y) {
		return bdd_ref::flip_out(x) == y;
	}

	// Intern the decoded node n, see add(v, h, l)
	static bdd_ref add(const bdd_node_t& n) { return add(n.v, n.h, n.l); }

	// An explicitly packed table must stop before its next id would wrap.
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
	// the children of the skeletons; entry 0 holds the constants and
	// stays. The memos may name a freed entry, so they are emptied. Only
	// between units of work: a reference kept anywhere but in roots may
	// name a freed entry afterwards.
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
			if (const auto* s = std::get_if<node_skeleton<bdd_ref>>(&V[i]))
				todo.push_back(s->h.idx()), todo.push_back(s->l.idx());
		}
		size_t end = V.size();
		while (end > 1 && !live[end - 1]) --end;
		// Reserve before mutating V or its free list: an allocation
		// failure must leave every interned index and free slot valid.
		free_ids.reserve(static_cast<size_t>(std::count(live.begin(),
			live.begin() + static_cast<std::ptrdiff_t>(end), false)));
		while (V.size() > end) V.pop_back();
		free_ids.clear();
		for (size_t i = end; i-- > 1; )
			if (!live[i]) free_ids.push_back(i);
		auto dead = [&live](const auto& e) { return !live[e.second]; };
		std::erase_if(Mn, dead);
		std::erase_if(Mb, dead);
		and_memo.clear();
		all_memo.clear();
	}

	// shiftW-bit shifts hold variables below 2^shiftW; the mask of a
	// bdd_reference would turn a larger one into another variable, or
	// into the leaf marker 0 (see bdd_node_table_exhausted)
	static bool shift_full(uint_t v) {
		if (uint64_t{v} < (uint64_t{1} << o.shiftW)) return false;
		return bdd_node_table_exhausted = true;
	}

	// Canonicalizing node constructor ("mk"): returns the unique
	// reference denoting (v ? h : l). Collapses h == l; orders the
	// children by id, recording a swap in the reference's in bit;
	// normalizes the stored node so its low child is non-inverted,
	// moving the complement into the reference's out bit -- so a
	// function and its complement share one stored node. The children
	// are rebased to v-relative form and the variable-free skeleton is
	// interned; v travels in the returned reference's shift field.
	static bdd_ref add(uint_t v, bdd_ref h, bdd_ref l) {
		if (h == l) return h;
		// the limits of the command, checked before any table changes; a
		// limit ends the operation, and the memos keep only finished ones
		poll_limits();
		static const bool counted =
			(add_memory_accountant(&table_bytes), true);
		(void)counted;
		if (shift_full(v)) return F;
#ifdef DEBUG
		if (!leaf(l)) assert(var_cmp(v, get_node(l).v));
		if (!leaf(h)) assert(var_cmp(v, get_node(h).v));
#endif
		bool in = false, out = false;
		if(h.id < l.id)
			std::swap(h, l), in = true;
		if (l.out) {
			h = bdd_ref::flip_out(h);
			l = bdd_ref::flip_out(l);
			out = true;
		}
		h = bdd_ref::to_shift_node(h, v);
		l = bdd_ref::to_shift_node(l, v);
		node_skeleton<bdd_ref> n(h, l);
		if (auto it = Mn.find(n); it != Mn.end())
			return bdd_ref(in, out, v, it->second);
		if (table_full()) return F;
		// store puts the node in V first: a failed allocation leaves no
		// handle to a node that is not there
		const size_t id = store(n);
		Mn.emplace(n, id);
		return bdd_ref(in, out, v, id);
	}

	// The bytes of one entry of the hash table M: its value, and a word
	// each for the link to the next entry, the cached hash, the
	// allocator's header and the bucket pointer. Taken from the sizes of
	// the types, which the width of a reference changes.
	template <typename M>
	static constexpr uint64_t entry_bytes =
		sizeof(typename M::value_type) + 4 * sizeof(void*);

	// The bytes of the node table, its free list, its interning maps and
	// the memos, as the memory limit accounts them (global_limits.h). A
	// slot a sweep freed stays in V and leaves Mn. An entry of the ordered
	// map Mb has five words: three links, its color and the allocator's
	// header.
	static uint64_t table_bytes() {
		return uint64_t{ V.size() } * sizeof(V[0])
			+ uint64_t{ free_ids.size() } * sizeof(size_t)
			+ uint64_t{ Mn.size() } * entry_bytes<decltype(Mn)>
			+ uint64_t{ Mb.size() } * (entry_bytes<decltype(Mb)>
				+ sizeof(void*))
			+ uint64_t{ and_memo.size() } * entry_bytes<decltype(and_memo)>
			+ uint64_t{ all_memo.size() } * entry_bytes<decltype(all_memo)>;
	}

	// Intern the leaf constant b and return its reference; false and
	// true map to F and T, and an already interned ~b is reused via the
	// out bit
	static bdd_ref add(const B& b) {
		if (b == false) return F;
		if (b == true) return T;
		if (auto it = Mb.find(b); it != Mb.end()) return bdd_ref(0,0,it->second);
		else if ((it = Mb.find(~b)) != Mb.end()) return bdd_ref(0,1,it->second);
		if (table_full()) return F;
		const size_t id = store(b);
		Mb.emplace(b, id);
		return bdd_ref(0, 0, id);
	}

	// Decode a reference to a decision node: restore the children's
	// absolute variables from the stored skeleton, then apply the in
	// inverter (swap the children) and the out inverter (flip the
	// children's out bits).
	static bdd_node_t get_node(bdd_ref n) {
		const node_skeleton<bdd_ref>& s =
			std::get<node_skeleton<bdd_ref>>(V[n.idx()]);
		bdd_ref h = bdd_ref::to_bdd_node(s.h, n.shift),
			l = bdd_ref::to_bdd_node(s.l, n.shift);
		if (n.in) std::swap(h, l);
		if (n.out) h = bdd_ref::flip_out(h), l = bdd_ref::flip_out(l);
		return bdd_node_t(n.shift, h, l);
	}

	// Decode a reference known to denote a leaf: its constant,
	// complemented by the out inverter
	static B get_elem(bdd_ref n) {
		const B& b = std::get<B>(V[n.idx()]);
		return n.out ? ~b : b;
	}

	// Decode a reference into the bdd value it denotes
	static bdd get(bdd_ref n) {
		return leaf(n) ? bdd(get_elem(n)) : bdd(get_node(n));
	}

	// The literal of variable |v|: positive v gives the function "v",
	// negative v its complement; registers |v| in var_dict
	static bdd_ref bit(int_t v) {
		// Avoid later name clash by adding any new variable to dictionary;
		// the report of a stale or corrupt id waits for the next boundary
		note_pending_failure(var_dict(v>0?v:-v));
		const uint_t av = lit_var(v);
		return v > 0 ? add(av, T, F) : add(av, F, T);
	}

	// Complement: O(1) out-bit flip
	static bdd_ref bdd_not(bdd_ref x) { return bdd_ref::flip_out(x); }

	// Conjunction with a constant of B, pushed down into the leaves
	static bdd_ref bdd_and(bdd_ref x, const B& b) {
		if (x == T) return add(b);
		if (x == F) return F;
		if (check_cache(x, add(b), and_memo)) return x;
		if (leaf(x)) return add(b & get_elem(x));
		const bdd_node_t nx = get_node(x);
		bdd_ref y = add(nx.v, bdd_and(nx.h, b), bdd_and(nx.l, b));
#ifdef DEBUG
		if (b == true) assert(y == x);
#endif
		return update_cache(x, add(b), y, and_memo), y;
	}

	// The cases of the conjunction that need no descent: a terminal, a
	// complement pair, a memo hit, or (over B) a leaf operand. On true r
	// is the answer; on false x and y are in canonical order and are the
	// memo key of the node to expand.
	static bool and_shortcut(bdd_ref& x, bdd_ref& y, bdd_ref& r) {
		if (x == F || y == F) return r = F, true;
		if (x == T) return r = y, true;
		if (y == T) return r = x, true;
		if (negation_of(x, y)) return r = F, true;
		mk_order_canonical(x,y);
		r = x;
		if (check_cache(r, y, and_memo)) return true;
		if (leaf(x)) return r = bdd_and(y, get_elem(x)), true;
		if (leaf(y)) return r = bdd_and(x, get_elem(y)), true;
		return false;
	}

	// Conjunction by Shannon expansion on the earlier top variable,
	// with terminal cases, O(1) complement detection, canonical
	// operand order and memoization. The expansion runs on a stack of
	// its own: it is one level deep per variable, and a conjunction of
	// many distinct variables would exhaust the call stack.
	static bdd_ref bdd_and(bdd_ref x, bdd_ref y) {
		// An operand pair whose two cofactor pairs are being conjoined:
		// (hx, hy) for the high branch, (lx, ly) for the low one. h
		// holds the high result once have_h is set.
		struct frame {
			bdd_ref x, y, hx, hy, lx, ly, h;
			uint_t v;
			bool have_h;
		};
		std::vector<frame> st;
		bdd_ref res;
		// true when the pair is answered at once, in res; otherwise a
		// frame for it is pushed
		auto enter = [&](bdd_ref a, bdd_ref b) {
			if (and_shortcut(a, b, res)) return true;
			const bdd_node_t na = get_node(a), nb = get_node(b);
			frame f{ a, b, {}, {}, {}, {}, {}, 0, false };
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
				update_cache(f.x, f.y, res, and_memo);
				st.pop_back();
				if (st.empty()) return res;
			}
		}
	}

	// Disjunction: derived from bdd_and by De Morgan, complement being
	// free
	static bdd_ref bdd_or(bdd_ref x, bdd_ref y){
		return bdd_ref::flip_out(
			bdd_and(bdd_ref::flip_out(x), bdd_ref::flip_out(y)));
	}

	// Existential quantification of variable v, derived from all() by
	// De Morgan
	static bdd_ref ex(bdd_ref x, uint_t v) {
		return bdd_ref::flip_out(all(bdd_ref::flip_out(x), v));
	}

	// Universal quantification of variable v: the v node is replaced
	// by the conjunction of its branches; memoized. It descends on a
	// stack of its own, one level per variable above v.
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
			const bdd_node_t na = get_node(a);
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

	// Value of x universally quantified over all of its variables:
	// the conjunction of all leaf constants (short-circuits at zero).
	static B get_uelim(bdd_ref x) {
		std::map<bdd_ref, B> memo;
		return fold_leaves(x, true, memo);
	}

	// Value of x existentially quantified over all of its variables:
	// the disjunction of all leaf constants (short-circuits at one).
	static B get_eelim(bdd_ref x) {
		std::map<bdd_ref, B> memo;
		return fold_leaves(x, false, memo);
	}

	// The meet (@p all) or the join of the leaf constants of x, each node
	// folded once; a meet stops at zero and a join at one.
	static B fold_leaves(bdd_ref x, bool all, std::map<bdd_ref, B>& memo) {
		if (leaf(x)) return get_elem(x);
		if (auto it = memo.find(x); it != memo.end()) return it->second;
		const bdd_node_t nx = get_node(x);
		B r = fold_leaves(nx.h, all, memo);
		if (!(all ? r == false : r == true))
			r = all ? r & fold_leaves(nx.l, all, memo)
				: r | fold_leaves(nx.l, all, memo);
		return memo.emplace(x, r).first->second;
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

	// Substitute the function `with` for variable v. `with` may hold
	// variables ordered before v, so the result is the ite of `with`
	// over the two cofactors of x by v.
	static bdd_ref subst(bdd_ref x, uint_t v, bdd_ref with) {
		return ite(with, cofactor(x, v, true), cofactor(x, v, false));
	}

	// Restrict v := 1 (the high cofactor with respect to v) when high
	// is true, v := 0 (the low cofactor) otherwise
	static bdd_ref cofactor(bdd_ref x, uint_t v, bool high) {
		std::map<bdd_ref, bdd_ref> memo;
		return cofactor(x, v, high, memo);
	}

	// cofactor, each node once: memo holds the nodes of x done so far
	static bdd_ref cofactor(bdd_ref x, uint_t v, bool high,
		std::map<bdd_ref, bdd_ref>& memo)
	{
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

	// Enumerate the DNF of x: for every path to a nonzero leaf, call
	// f with the leaf constant and the path's literals (+var for the
	// high branch, -var for the low). Stops and returns false as
	// soon as f does; v is the caller-supplied (normally empty) path
	// accumulator
	static bool dnf(bdd_ref x, std::vector<int_t>& v,
		std::function<bool(const std::pair<B, std::vector<int_t>>&)> f)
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
			if (leaf(y)) {
				const B c = get_elem(y);
				return c == false || f({c, v});
			}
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

	// The number of DNF clauses of x (its paths to a nonzero leaf),
	// counted once per node, not per path; saturates at cap. The walk
	// runs on a stack of its own (fold_dag): the BDD may be as deep as it
	// has variables.
	static size_t dnf_clauses(bdd_ref x, size_t cap,
		std::map<bdd_ref, size_t>& memo)
	{
		return fold_dag<size_t>(x,
			[&](bdd_ref y, size_t& out) {
				if (leaf(y))
					return out = get_elem(y) == false ? 0 : 1,
						true;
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
	// Prints at most budget nodes; false when it ran out, after closing
	// the parentheses it had opened. It runs on a stack of its own: the
	// text nests as deep as the BDD has variables.
	static bool print_factored(std::ostream& os, bdd_ref x, size_t& budget,
		const auto& name)
	{
		auto is_true = [](bdd_ref y) {
			return leaf(y) && get_elem(y) == true; };
		auto is_false = [](bdd_ref y) {
			return leaf(y) && get_elem(y) == false; };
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
				const B c = get_elem(y);
				if (c == true) os << '1';
				else if (c == false) os << '0';
				else os << '{' << c << '}';
				continue;
			}
			if (budget == 0) {
				// out of budget: only the parentheses already
				// opened remain to close
				for (const item& r : st)
					if (r.kind == item::close) os << ')';
				return false;
			}
			--budget;
			const bdd_node_t n = get_node(y);
			const std::string v = name(n.v);
			if (negation_of(n.h, n.l)) {
				if (is_false(n.l)) os << v;
				else if (is_true(n.l)) os << v << '\'';
				else os << v << " ^ ", sub(n.l);
			} else if (is_false(n.l)) {
				if (is_true(n.h)) os << v;
				else os << v << ' ', sub(n.h);
			} else if (is_false(n.h)) {
				if (is_true(n.l)) os << v << '\'';
				else os << v << "' ", sub(n.l);
			} else if (is_true(n.h)) os << v << " | ", sub(n.l);
			else if (is_true(n.l)) os << v << "' | ", sub(n.h);
			else {
				os << v << ' ';
				sub(n.l);
				st.push_back({ item::text, {}, " | " + v + "' " });
				sub(n.h);
			}
		}
		return true;
	}

	// Collect the variables x depends on into s. Each node is read once:
	// two nodes of one variable can hold different variables below them.
	static void get_vars(bdd_ref x, std::set<int_t>& s) {
		std::set<bdd_ref> seen;
		std::vector<bdd_ref> todo{ x };
		while (!todo.empty()) {
			const bdd_ref y = todo.back();
			todo.pop_back();
			if (leaf(y) || !seen.insert(y).second) continue;
			const bdd_node_t n = get_node(y);
			// Variable indices are non-negative.
			s.insert(signed_lit(n.v, false));
			todo.push_back(n.h);
			todo.push_back(n.l);
		}
	}

	// if-then-else: x ? y : z
	static bdd_ref ite(bdd_ref x, bdd_ref y, bdd_ref z) {
		return bdd_or(bdd_and(x, y), bdd_and(bdd_not(x),z));
	}

	// Given x with at least one zero, fill m with a constant of B per
	// variable such that x evaluates to zero under m -- a witness
	// zero, as used by the LGRS construction (see bdd_handle::lgrs).
	// x == F succeeds with the empty map; an x with no zero is an
	// error.
	static result<bool> get_one_zero(bdd_ref, std::map<int_t, B>&);

	// Simultaneously substitute the mapped functions for the mapped
	// variables, bottom-up; variables absent from m are kept
	static bdd_ref compose(bdd_ref x, const std::map<int_t, bdd_ref>& m) {
		std::map<bdd_ref, bdd_ref> memo;
		return compose(x, m, memo);
	}

	// compose, each node once: memo holds the nodes of x done so far
	static bdd_ref compose(bdd_ref x, const std::map<int_t, bdd_ref>& m,
		std::map<bdd_ref, bdd_ref>& memo)
	{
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

	// Evaluate x to a constant of B under the assignment m; m must
	// include all vars in x, otherwise use compose()
	static B eval(bdd_ref x, const std::map<int_t, B>& m) {
		std::map<bdd_ref, B> memo;
		return eval(x, m, memo);
	}

	// eval over B, each node once: memo holds the nodes of x done so far
	static B eval(bdd_ref x, const std::map<int_t, B>& m,
		std::map<bdd_ref, B>& memo)
	{
		if (leaf(x)) return get_elem(x);
		if (auto it = memo.find(x); it != memo.end()) return it->second;
		const bdd_node_t n = get_node(x);
		B a = eval(n.h, m, memo), b = eval(n.l, m, memo);
		// at() throws for a missing variable, in a release build too
		const B& v = m.at(static_cast<int_t>(n.v));
		return memo.emplace(x, (v & a) | (~v & b)).first->second;
	}
};

template<typename B, bdd_options o>
result<bool> bdd<B, o>::get_one_zero(bdd_ref x, std::map<int_t, B>& m) {
	result<bool> r;
	if (leaf(x)) {
		if (!(get_elem(x) == false))
			return r.with_assert_check_error(code::invalid_argument,
				"a function that is zero nowhere has no zero witness");
		return m.clear(), r.with_assert_check_value(true);
	}
	const bdd_node_t n = get_node(x);
	// Boole: v h | v' l is zero at v = l wherever h l is zero.
	TAU_TRY([[maybe_unused]] bool ok, get_one_zero(bdd_and(n.h, n.l), m));
	// h l may not mention a variable of l; any value does for it.
	std::set<int_t> vars;
	get_vars(n.l, vars);
	for (int_t v : vars) m.emplace(v, B::zero());
	m.emplace((int_t) n.v, eval(n.l, m));
	return r.with_assert_check_value(true);
}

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

/* Specialization of the BDD engine for the two-element algebra Bool:
 * a classical BDD. The only constants are T and F, held as sentinel
 * universe entries (see bdd_init), so a bdd value IS a
 * decision node (no variant, no Mb leaf map) and leaf(ref) is an id
 * test. Members not commented here follow the contracts documented on
 * the primary template above. Additions over the primary template:
 * the exclusive or bdd_xor with its xor_memo cache, the n-ary
 * conjunction bdd_and_many with its am_* machinery and the
 * and_many_memo cache, the relational product and_exists with its
 * and_ex_memo cache, and the node cap (NODE_CAP, see bdd_node_cap). Its
 * operation memos are direct-mapped (bdd_cache) and its unique table open
 * addressed (bdd_unique_table). As in the primary template, a sweep frees
 * the entries no handle reaches and their ids are reused, the tables are
 * charged to the memory limit (table_bytes), building a node polls the
 * command's limits, and the walks that descend one level per variable run
 * on stacks of their own.
 */

template<bdd_options o>
struct bdd<Bool, o> : bdd_node<bdd_reference<o.has_varshift(), o.has_inv_order(), o.id_bits(), o.shiftW>>,
		      bdd_node_cap<o> {
	using bdd_ref = bdd_reference<o.has_varshift(), o.has_inv_order(), o.id_bits(), o.shiftW>;
	typedef bdd_node<bdd_ref> bdd_node_t;

	bdd(uint_t v, bdd_ref h, bdd_ref l) : bdd_node_t(v, h, l) {}
	explicit bdd(const auto& n) : bdd_node_t(n) {}

	inline static std::conditional<o.has_varshift(),
		std::vector<node_skeleton<bdd_ref>>, std::vector<bdd>>::type V;
	// What the unique table keys; an entry of V is no smaller.
	typedef std::conditional_t<o.has_varshift(),
		node_skeleton<bdd_ref>, bdd_node_t> entry_t;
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

	// Constant test by universe id: with output inverters T and F
	// share sentinel entry 0, otherwise they are entries 0 and 1
	static bool leaf (bdd_ref x) {
		if constexpr (o.has_inv_out()) return x.id == 0;
		else return x.id < 2;
	}

	static bool (*var_cmp)(uint_t, uint_t);
	// Strict reference order for bdd_and_many operand lists, agreeing
	// with ==; the out-inverted twin sorts first, so duplicates and
	// complement pairs end up adjacent after sorting (see am_sort)
	static bool (*am_cmp)(const bdd_ref&, const bdd_ref&);

	// Caches for bdd operations
	inline static bdd_cache<std::array<bdd_ref,2>, bdd_ref> and_memo;
	inline static std::unordered_map<std::vector<bdd_ref>, bdd_ref> and_many_memo;
	// The bytes of the operand lists and_many_memo keeps
	inline static uint64_t and_many_bytes = 0;
	inline static bdd_cache<std::array<bdd_ref,2>, bdd_ref> or_memo;
	inline static bdd_cache<std::array<bdd_ref,2>, bdd_ref> xor_memo;
	inline static bdd_cache<bdd_ref, bdd_ref> not_memo;
	inline static bdd_cache<std::pair<bdd_ref, uint_t>, bdd_ref> ex_memo;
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

	static bool check_cache(bdd_ref& x, const auto& cache) {
		if (memos_off()) return x = F, true;
		if constexpr (o.has_varshift() && o.has_inv_order()) {
			if (auto it = cache.find(bdd_ref::to_cache_node(x, x.shift));
				it != cache.end()) {
				x = bdd_ref::from_cache_node(it->second, x.shift);
				return true;
			} else return false;
		}
		if constexpr (o.has_varshift()) {
			if (auto it = cache.find(bdd_ref::to_shift_node(x, x.shift));
				it != cache.end()) {
				x = bdd_ref::to_bdd_node(it->second, x.shift);
				return true;
			} else return false;
		} else {
			if (auto it = cache.find(x); it != cache.end())
				return x = it->second, true;
			else return false;
		}
	}

	static bool check_cache(bdd_ref& x, bdd_ref y, const auto& cache) {
		if (memos_off()) return x = F, true;
		if constexpr (o.has_varshift() && o.has_inv_order()) {
			auto d = std::max(x.shift, y.shift);
			if (auto it = cache.find({bdd_ref::to_cache_node(x, d),
						  bdd_ref::to_cache_node(y, d)});
				it != cache.end()) {
				x = bdd_ref::from_cache_node(it->second, d);
				return true;
			} else return false;
		}
		if constexpr (o.has_varshift()) {
			auto d = std::min(x.shift, y.shift);
			if (auto it = cache.find({bdd_ref::to_shift_node(x, d),
						  bdd_ref::to_shift_node(y, d)});
				it != cache.end()) {
				x = bdd_ref::to_bdd_node(it->second, d);
				return true;
			} else return false;
		} else {
			if (auto it = cache.find({x,y}); it != cache.end())
				return x = it->second, true;
			else return false;
		}
	}

	static bool check_cache(bdd_ref& x, uint_t v, const auto& cache){
		if (memos_off()) return x = F, true;
		if constexpr (o.has_varshift() && o.has_inv_order()) {
			if (auto it = cache.find(
				{bdd_ref::to_cache_node(x, x.shift),
				 x.shift + 1 - v}); it != cache.end()) {
				x = bdd_ref::from_cache_node(it->second, x.shift);
				return true;
			} else return false;
		}
		if constexpr (o.has_varshift()) {
			if (auto it = cache.find(
					{bdd_ref::to_shift_node(x, x.shift),
					 v - (x.shift - 1)}); it != cache.end()) {
				x = bdd_ref::to_bdd_node(it->second, x.shift);
				return true;
			} else return false;
		} else {
			if (auto it = cache.find({x,v}); it != cache.end())
				return x = it->second, true;
			else return false;
		}
	}

	static void update_cache(bdd_ref x, bdd_ref r, auto& cache) {
		if (memos_off()) return;
		if constexpr (o.has_varshift() && o.has_inv_order()) {
			cache.emplace(bdd_ref::to_cache_node(x, x.shift),
				      bdd_ref::to_cache_node(r, x.shift));
		} else if constexpr (o.has_varshift()) {
			cache.emplace(bdd_ref::to_shift_node(x, x.shift),
				      bdd_ref::to_shift_node(r, x.shift));
		} else cache.emplace(std::move(x), std::move(r));
	}

	static void update_cache(bdd_ref x, uint_t v, bdd_ref r, auto& cache) {
		if (memos_off()) return;
		if constexpr (o.has_varshift() && o.has_inv_order()) {
			cache.emplace(std::pair<bdd_ref, uint_t>{
				bdd_ref::to_cache_node(x, x.shift),
				x.shift + 1 - v},
				      bdd_ref::to_cache_node(r, x.shift));
		} else if constexpr (o.has_varshift()) {
			cache.emplace(std::pair<bdd_ref, uint_t>{
					      bdd_ref::to_shift_node(x, x.shift),
					      v - (x.shift - 1)},
				      bdd_ref::to_shift_node(r, x.shift));
		} else cache.emplace(
			std::pair<bdd_ref, uint_t>{std::move(x), v}, std::move(r));
	}

	static void update_cache(bdd_ref x, bdd_ref y, bdd_ref r, auto &cache) {
		if (memos_off()) return;
		if constexpr (o.has_varshift() && o.has_inv_order()) {
			auto d = std::max(x.shift, y.shift);
			cache.emplace(std::array<bdd_ref, 2>{
				bdd_ref::to_cache_node(x, d),
				bdd_ref::to_cache_node(y, d)},
				      bdd_ref::to_cache_node(r, d));
		} else if constexpr (o.has_varshift()) {
			auto d = std::min(x.shift, y.shift);
			cache.emplace(std::array<bdd_ref, 2>{
					      bdd_ref::to_shift_node(x, d),
					      bdd_ref::to_shift_node(y, d)},
				      bdd_ref::to_shift_node(r, d));
		} else cache.emplace(
			std::array<bdd_ref, 2>{std::move(x), std::move(y)},
			std::move(r));
	}

	static void mk_order_canonical(bdd_ref& x, bdd_ref& y) {
		if constexpr (o.has_varshift())
			if (x.id == y.id && x.shift > y.shift) std::swap(x, y);
		if(x.id > y.id) std::swap(x,y);
	}

	// Fast check only if output inverters are enabled
	static bool negation_of(bdd_ref x, bdd_ref y) {
		if constexpr (o.has_inv_out()) {
			return bdd_ref::flip_out(x) == y;
		} else return false;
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
		// T and F: entry 0, and entry 1 without output inverters
		constexpr size_t constants = o.has_inv_out() ? 1 : 2;
		std::vector<bool> live(V.size());
		for (size_t i = 0; i < constants; ++i) live[i] = true;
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
		while (end > constants && !live[end - 1]) --end;
		std::vector<size_t> ids;
		ids.reserve(static_cast<size_t>(std::count(live.begin(),
			live.begin() + static_cast<std::ptrdiff_t>(end), false)));
		for (size_t i = end; i-- > constants; )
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
		release(and_memo), release(and_many_memo), release(or_memo);
		release(xor_memo), release(not_memo), release(ex_memo);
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
			+ uint64_t{ and_memo.bytes() } + uint64_t{ or_memo.bytes() }
			+ uint64_t{ xor_memo.bytes() } + uint64_t{ not_memo.bytes() }
			+ uint64_t{ ex_memo.bytes() } + uint64_t{ all_memo.bytes() }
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
		if constexpr (o.has_varshift()) {
			if (uint64_t{v} < (uint64_t{1} << o.shiftW)) return false;
			return bdd_node_table_exhausted = true;
		} else return false;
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
		if constexpr (o.has_inv_in())
			if(h.id < l.id)
				std::swap(h, l), in = true;
		if constexpr (o.has_inv_out())
			if (l.out) {
				h = bdd_ref::flip_out(h);
				l = bdd_ref::flip_out(l);
				out = true;
			}
		if constexpr (o.has_varshift()) return add_with_shift(v, h, l, in, out);
		else return add_without_shift(v, h, l, in, out);
	}

	static bdd_ref
	add_without_shift(uint_t v, const bdd_ref &h, const bdd_ref &l, bool in,
			  bool out) {
		bdd_node_t n(v, h, l);
		if (const size_t i = Mn.find(n); i != Mn.npos)
			return bdd_ref(in, out, i);
		if (cap_reached()) return F;
		if (table_full()) return F;
		// store puts the node in V first: a failed allocation leaves no
		// index in Mn of an entry that is not there
		const size_t id = store(n);
		Mn.emplace(n, id);
		return bdd_ref(in, out, id);
	}

	static bdd_ref
	add_with_shift(uint_t v, bdd_ref &h, bdd_ref &l, bool in, bool out) {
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

	// Decode a reference into its node view (see the primary
	// template's get); constant references decode to the degenerate
	// sentinel node, so callers test leaf(n) first where it matters
	static bdd get(bdd_ref n) {
		constexpr auto get_bdd_node = [](const bdd_ref n) {
			if constexpr (o.has_varshift()) {
				const node_skeleton<bdd_ref>& s = V[n.idx()];
				return bdd(n.shift, bdd_ref::to_bdd_node(s.h, n.shift),
					   bdd_ref::to_bdd_node(s.l, n.shift));
			} else return V[n.idx()];
		};
#ifdef DEBUG
		if constexpr (!o.has_inv_out()) assert(!n.out);
		if constexpr (!o.has_inv_in()) assert(!n.in);
#endif
		const auto& b = get_bdd_node(n);
		if (!n.out) {
			if constexpr (!o.has_inv_in()) return b;
			return !n.in ? b : bdd(b.v, b.l, b.h);
		}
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
		if constexpr (o.has_inv_out()) return bdd_ref::flip_out(x);
		else {
			if (x == T) return F;
			if (x == F) return T;
			if (check_cache(x, not_memo)) return x;
			const bdd& xx = get(x);
			auto r = add(xx.v, bdd_not(xx.h), bdd_not(xx.l));
			return update_cache(x, r, not_memo), r;
		}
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
				if constexpr (o.has_inv_out())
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
		if constexpr (o.has_varshift()) return x.shift;
		else return V[x.idx()].v;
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

	/* One expansion step of the n-ary conjunction: picks m, the
	 * smallest top variable among the conjuncts of v, and fills h/l
	 * with each conjunct's high/low cofactor by m (the conjunct
	 * itself when m is not its top variable). Conjuncts common to h
	 * and l are factored out: they are conjoined once recursively and
	 * the result is re-inserted into both lists. v is expected
	 * am_sorted and free of constants.
	 *
	 * Returns:
	 * - 0: neither branch resolved -- the result is
	 *      add(m, bdd_and_many(h), bdd_and_many(l))
	 * - 1: the whole conjunction is resolved; res holds the final
	 *      result (always F as written)
	 * - 2: the low branch is F -- the result is
	 *      add(m, bdd_and_many(h), F)
	 * - 3: the high branch is F -- the result is
	 *      add(m, F, bdd_and_many(l))
	 */
	static size_t bdd_and_many_iter(const std::vector<bdd_ref>& v,
		std::vector<bdd_ref> &h, std::vector<bdd_ref> &l, bdd_ref &res,
		uint_t &m)
	{
		m = top_var(v[0]);
		for (size_t i = 1; i != v.size(); ++i)
			if (!leaf(v[i])) {
				if (top_var(v[i]) < m) m = top_var(v[i]);
			} else if (v[i] == F) return res = F, 1;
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
		// two returns: gcc reads `c ? res = F, 1 : 2` as an int converted to
		// size_t (-Wsign-conversion)
		if (low_false) {
			if (high_false) return res = F, 1;
			return 2;
		}
		am_sort(h), am_sort(l);
		high_false = high_false || (h.size() && h[0] == F);
		if (l.size() && l[0] == F) return high_false ? 3 : 2;
		if (high_false) return 3;
		std::vector<bdd_ref> x;
		set_intersection(h.begin(), h.end(), l.begin(), l.end(),
						back_inserter(x), am_cmp);
		am_sort(x);
		if (x.size() > 1) {
			for (size_t n = 0; n < h.size();)
				if (hasbc(x, h[n], am_cmp))
					h.erase(h.begin() + static_cast<std::ptrdiff_t>(n));
				else ++n;
			for (size_t n = 0; n < l.size();)
				if (hasbc(x, l[n], am_cmp))
					l.erase(l.begin() + static_cast<std::ptrdiff_t>(n));
				else ++n;
			h.shrink_to_fit(), l.shrink_to_fit(), x.shrink_to_fit();
			bdd_ref r = bdd_and_many(std::move(x));
			if (r == F) return res = F, 1;
			if (r != T) {
				if (!hasbc(h, r, am_cmp)) h.push_back(r), am_sort(h);
				if (!hasbc(l, r, am_cmp)) l.push_back(r), am_sort(l);
			}
		}
		return 0;
	}

	// n-ary conjunction: normalizes via am_sort, then Shannon-expands
	// on the smallest top variable via bdd_and_many_iter; results are
	// memoized per operand list of three or more in and_many_memo
	static bdd_ref bdd_and_many(std::vector<bdd_ref> v) {
		am_sort(v);
		if (v.empty()) return T;
		if (v.size() == 1) return v[0];
		// bdd_and memoises a pair already.
		if (v.size() == 2) return bdd_and(v[0], v[1]);
		// As in check_cache: a capped expansion would visit every path.
		if constexpr (o.has_node_cap())
			if (bdd::node_cap_reached || bdd::stopped_by_hook) return F;
		auto it = and_many_memo.find(v);
		if (it != and_many_memo.end()) return it->second;
		bdd_ref res = F, h, l;
		uint_t m = 0;
		std::vector<bdd_ref> vh, vl;
		switch (bdd_and_many_iter(v, vh, vl, res, m)) {
			case 0: l = bdd_and_many(std::move(vl)),
					h = bdd_and_many(std::move(vh));
				break;
			case 1: return memo_and_many(v, res);
			case 2: h = bdd_and_many(std::move(vh)), l = F; break;
			case 3: h = F, l = bdd_and_many(std::move(vl)); break;
			default: { DBG(assert(false)); }
		}
		return memo_and_many(v, bdd::add(m, h, l));
	}

	// Record r as the conjunction of v (no write while memos_off) and
	// return r
	static bdd_ref memo_and_many(const std::vector<bdd_ref>& v, bdd_ref r) {
		if (!memos_off() && and_many_memo.emplace(v, r).second)
			and_many_bytes += uint64_t{ v.capacity() } * sizeof(bdd_ref);
		return r;
	}


	static bdd_ref bdd_or(bdd_ref x, bdd_ref y){
		if constexpr (o.has_inv_out())
			return bdd_ref::flip_out(
				bdd_and(bdd_ref::flip_out(x), bdd_ref::flip_out(y)));
		else {
			return apply2(x, y, or_memo,
				[](bdd_ref& a, bdd_ref& b, bdd_ref& r, bool&) {
					if (a == T || b == T) return r = T, true;
					if (a == F) return r = b, true;
					if (b == F) return r = a, true;
					if (negation_of(a, b)) return r = T, true;
					mk_order_canonical(a, b);
					r = a;
					return check_cache(r, b, or_memo);
				});
		}
	}

	// Existential quantification; unlike the primary template it is
	// derived from all() by De Morgan when output inverters make
	// complement free
	static bdd_ref ex(bdd_ref x, uint_t v) {
		if constexpr (o.has_inv_out())
			return bdd_ref::flip_out(all(bdd_ref::flip_out(x), v));
		else return quantify1(x, v, false, ex_memo);
	}

	static bdd_ref all(bdd_ref x, uint_t v) {
		return quantify1(x, v, true, all_memo);
	}

	// Quantification of variable v, universal (the v node becomes the
	// conjunction of its branches) or existential (their disjunction),
	// memoized in cache. It descends on a stack of its own, one level per
	// variable above v.
	static bdd_ref quantify1(bdd_ref x, uint_t v, bool universal,
		auto& cache)
	{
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
			if (check_cache(res, v, cache)) return true;
			if (leaf(a)) return res = a, true;
			const bdd na = get(a);
			if (var_cmp(na.v, v)) {
				st.push_back({ a, na.h, na.l, {}, na.v, false });
				return false;
			}
			if (var_cmp(v, na.v)) res = a;
			else res = universal ? bdd_and(na.h, na.l)
				: bdd_or(na.h, na.l);
			update_cache(a, v, res, cache);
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
				update_cache(f.x, v, res, cache);
				st.pop_back();
				if (st.empty()) return res;
			}
		}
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
		if (leaf(x)) return x;
		const bdd &nx = get(x);
		vs = vs.subspan(static_cast<size_t>(std::lower_bound(vs.begin(),
			vs.end(), nx.v, var_cmp) - vs.begin()));
		if (vs.empty()) return x;
		if (auto it = memo.find(x); it != memo.end()) return it->second;
		bdd_ref r;
		if (vs.front() != nx.v)
			r = add(nx.v, quantify(nx.h, vs, universal, memo),
				quantify(nx.l, vs, universal, memo));
		else {
			r = quantify(nx.h, vs.subspan(1), universal, memo);
			if (r != (universal ? F : T)) {
				const bdd_ref l =
					quantify(nx.l, vs.subspan(1), universal, memo);
				r = universal ? bdd_and(r, l) : bdd_or(r, l);
			}
		}
		memo.emplace(x, r);
		return r;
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
			for (size_t i = at; i < vs.size(); ++i) {
				if constexpr (!o.has_varshift()) rel.push_back(vs[i]);
				else if constexpr (o.has_inv_order())
					rel.push_back(d + 1 - vs[i]);
				else rel.push_back(vs[i] - (d - 1));
			}
			return it->second = and_ex_sets.try_emplace(std::move(rel),
				static_cast<uint_t>(and_ex_sets.size())).first->second;
		}
	};

	// x rebased to level d for a memo key, and back.
	static bdd_ref to_level(bdd_ref x, uint_t d) {
		if constexpr (!o.has_varshift()) return x;
		else if constexpr (o.has_inv_order())
			return bdd_ref::to_cache_node(x, d);
		else return bdd_ref::to_shift_node(x, d);
	}
	static bdd_ref from_level(bdd_ref x, uint_t d) {
		if constexpr (!o.has_varshift()) return x;
		else if constexpr (o.has_inv_order())
			return bdd_ref::from_cache_node(x, d);
		else return bdd_ref::to_bdd_node(x, d);
	}

	// The variables of c.vs from position at on are those left to
	// quantify; as in quantify, the operands' top variable tells which
	// of them still lie below.
	static bdd_ref and_exists(bdd_ref x, bdd_ref y, size_t at,
		and_ex_call& c)
	{
		if (x == F || y == F || negation_of(x, y)) return F;
		if (x == T || x == y) x = y, y = T;
		if (x == T) return T;
		const uint_t m = y == T || var_cmp(top_var(x), top_var(y))
			? top_var(x) : top_var(y);
		at = static_cast<size_t>(std::lower_bound(c.vs.begin() +
			static_cast<std::ptrdiff_t>(at), c.vs.end(), m, var_cmp)
			- c.vs.begin());
		if (at == c.vs.size()) return bdd_and(x, y);
		if (memos_off()) return F;
		std::array<bdd_ref, 2> pair{ to_level(x, m), to_level(y, m) };
		mk_order_canonical(pair[0], pair[1]);
		const std::pair<std::array<bdd_ref, 2>, uint_t> key{ pair,
			c.id(at, m) };
		if (auto it = and_ex_memo.find(key); it != and_ex_memo.end())
			return from_level(it->second, m);
		auto cofactor = [m](bdd_ref z, bool high) {
			if (leaf(z) || top_var(z) != m) return z;
			const bdd n = get(z);
			return high ? n.h : n.l;
		};
		bdd_ref r;
		if (c.vs[at] == m) {
			r = and_exists(cofactor(x, true), cofactor(y, true), at + 1, c);
			if (r != T) r = bdd_or(r, and_exists(cofactor(x, false),
				cofactor(y, false), at + 1, c));
		} else r = add(m,
			and_exists(cofactor(x, true), cofactor(y, true), at, c),
			and_exists(cofactor(x, false), cofactor(y, false), at, c));
		if (!memos_off()) and_ex_memo.emplace(key, to_level(r, m));
		return r;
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
	// Prints at most budget nodes; false when it ran out, after closing
	// the parentheses it had opened. It runs on a stack of its own: the
	// text nests as deep as the BDD has variables.
	static bool print_factored(std::ostream& os, bdd_ref x, size_t& budget,
		const auto& name)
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
			if (budget == 0) {
				// out of budget: only the parentheses already
				// opened remain to close
				for (const item& r : st)
					if (r.kind == item::close) os << ')';
				return false;
			}
			--budget;
			const bdd_node_t n = get_node(y);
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
		return true;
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
bool(*bdd<Bool, o>::var_cmp)(uint_t, uint_t) = [](uint_t vl, uint_t vr){
	if constexpr (!o.has_inv_order()) return vl < vr;
	else return vl > vr;
};

template<bdd_options o>
bool
(*bdd<Bool, o>::am_cmp)(const bdd_ref &, const bdd_ref &) = [](const bdd_ref &x,
							       const bdd_ref &y)
{
	// A strict order that agrees with ==, or set_intersection merges distinct
	// references.
	if (x.id != y.id) return x.id < y.id;
	if constexpr (o.has_varshift())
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
