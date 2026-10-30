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
#include <memory>
#include <functional>
#include <cmath>
#include <algorithm>
#include <iostream>
#include <limits>
#include <span>
#include <utility>

#include "backends/bdds/var_dict.h"
#include "boolean_algebras/bool_ba.h"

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
 * Ids are idW bits wide, so a table holds at most 2^idW entries. The node
 * that does not fit is not interned: F takes its place, and while the flag
 * is up every memoized operation answers F, so the result is unknown. No
 * memo, handle table or constant cache takes a write meanwhile, so what they
 * hold still describes exactly what it did before. The unit-of-work
 * boundaries turn the flag into an error without a value, empty the tree
 * caches the unknown result may have reached and lower the flag
 * (take_bdd_node_table_exhausted in tau_memory_budget.h).
 */
inline bool bdd_node_table_exhausted = false;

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
	constexpr bdd_options(auto idWidth, auto shiftWidth) :
		idW(static_cast<uint8_t>(idWidth)), shiftW(static_cast<uint8_t>(shiftWidth)) {}

public:
	// bit width for id and shift
	const uint8_t idW;
	const uint8_t shiftW;

	/// @brief Options with id width @p idWidth and shift width
	/// @p shiftWidth (ignored, set to 0, without VARSHIFT); the widths
	/// must sum to at most 62.
	constexpr static bdd_options
	create(const auto idWidth, const auto shiftWidth) {
		if constexpr (params & VARSHIFT) {
			DBG(assert(idWidth + shiftWidth <= 62));
			return bdd_options(idWidth, shiftWidth);
		} else {
			DBG(assert(idWidth <= 62));
			return bdd_options(idWidth, 0);
		}
	}

	/// @brief Default options: 18-bit ids and 12-bit shifts with
	/// VARSHIFT, 30-bit ids otherwise.
	constexpr static bdd_options create() {
		if constexpr (params & VARSHIFT)
			return bdd_options(18, 12);
		else return bdd_options(30, 0);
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
		hash_combine(seed, x.id + x.in);
		hash_combine(seed, x.shift + x.out);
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
		return (std::uint64_t{x.id} + x.in) ^ x.out;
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
 * a bdd value is either a decision node or a constant of B.
 *
 * Ownership/interning model: all state is static per (B, o)
 * instantiation. V is the append-only universe owning every node
 * (variable-free node_skeletons when shifters are on, full bdd_nodes
 * otherwise) and every interned leaf constant; Mn and Mb map nodes and
 * constants back to their V index so structurally equal bdds are
 * stored exactly once. Nodes are never freed. All functions are
 * denoted by lightweight bdd_ref values (index + inverter bits +
 * shift, see bdd_reference); T and F are the canonical constants.
 * The universe is seeded once by the static initializer I (bdd_init).
 *
 * Operation results are memoized in the *_memo caches; with shifters,
 * cache keys are shift-normalized (see check_cache) so entries are
 * shared between uniformly shifted instances of the same structure.
 */
template<typename B, bdd_options o = bdd_options<>::create()>
struct bdd : std::variant<bdd_node<bdd_reference<o.has_varshift(), o.has_inv_order(), o.idW, o.shiftW>>, B> {
	using bdd_ref = bdd_reference<o.has_varshift(), o.has_inv_order(), o.idW, o.shiftW>;
	typedef bdd_node<bdd_ref> bdd_node_t;
	typedef std::variant<bdd_node_t, B> base;
	static_assert(!o.has_node_cap(), "NODE_CAP is implemented for Bool only");

	// This class is placed into the bdd universe if variable shifters are used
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
	//bdd(const B& b) : base(b) {}

	// true iff this value / the referenced entry is a leaf constant
	bool leaf() const { return holds_alternative<B>(*this); }
	static bool leaf(bdd_ref n) { return holds_alternative<B>(V[n.idx()]); }
	// Variable-order comparator: var_cmp(a, b) is true when a comes
	// strictly before b in the BDD order (ascending by default,
	// descending with INV_ORDER)
	static bool (*var_cmp)(uint_t, uint_t);

	// Static-init hook: constructing I runs bdd_init<B, o>() once
	struct initializer { initializer(); };

	// The node universe: owns every node and interned leaf constant
	inline static std::conditional<o.has_varshift(),
			std::vector<bdd_skeleton>, std::vector<bdd>>::type V;
	// Interning map: node -> its index in V
	inline static std::conditional<o.has_varshift(),
			std::unordered_map<node_skeleton<bdd_ref>, size_t>,
			std::unordered_map<bdd_node_t, size_t>>::type Mn;
	// Interning map: leaf constant of B -> its index in V
	inline static std::map<B, size_t> Mb;
	// Canonical references to the constants one and zero
	inline static bdd_ref T, F;
	inline static initializer I;

	// Caches for bdd operations
	inline static std::unordered_map<std::array<bdd_ref,2>, bdd_ref> and_memo;
	inline static std::unordered_map<std::array<bdd_ref,2>, bdd_ref> or_memo;
	inline static std::unordered_map<bdd_ref, bdd_ref> not_memo;
	inline static std::unordered_map<std::pair<bdd_ref, uint_t>, bdd_ref> ex_memo;
	inline static std::unordered_map<std::pair<bdd_ref, uint_t>, bdd_ref> all_memo;

	/* Memo lookup/store with shift-normalized keys.
	 *
	 * With variable shifters, structurally equal bdds rooted at
	 * different variables share one skeleton and differ only in the
	 * shift fields, and the operations below commute with a uniform
	 * variable shift. Keys (operands, and for ex/all the quantified
	 * variable) are therefore rebased so the topmost variable of the
	 * operation becomes canonical, letting a single cache entry serve
	 * every shifted instance; the cached result is stored rebased the
	 * same way and is rebased back to the query's level on a hit.
	 * Variants: (x) rebases by x's own top variable; (x, v) also
	 * rebases the quantified variable v, in unsigned arithmetic so that
	 * a v above the top wraps and keeps its own key; (x, y) rebases
	 * both operands by their common reference level d (the first
	 * variable in the BDD order: max of the shifts with INV_ORDER, min
	 * otherwise), so only the operands' relative offset is keyed.
	 * Without shifters the keys are used as-is. check_cache returns
	 * true on a hit and replaces x with the (rebased) cached result.
	 */
	// With a full table every memoized operation answers F at once: the
	// result is unknown anyway, and without memo writes the recursion
	// would otherwise not be bounded by the memos.
	static bool check_cache(bdd_ref& x, const auto& cache) {
		if (bdd_node_table_exhausted) return x = F, true;
		if constexpr (o.has_varshift() && o.has_inv_order()) {
			if (auto it = cache.find(bdd_ref::to_cache_node(x, x.shift));
				it != cache.end()) {
				x = bdd_ref::from_cache_node(it->second, x.shift);
				return true;
			} else return false;
		}
		if constexpr (o.has_varshift()) {
			if (auto it = cache.find(bdd_ref::to_shift_node(x, x.shift));
				it != cache.end()){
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
		if (bdd_node_table_exhausted) return x = F, true;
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
			uint_t d = std::min(x.shift, y.shift);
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
		if (bdd_node_table_exhausted) return x = F, true;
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

	// Store result r under the key check_cache looks up for the same
	// operands, rebased the same way; no write while the node table is
	// exhausted.
	static void update_cache(bdd_ref x, bdd_ref r, auto& cache) {
		if (bdd_node_table_exhausted) return;
		if constexpr (o.has_varshift() && o.has_inv_order()) {
			cache.emplace(bdd_ref::to_cache_node(x, x.shift),
				      bdd_ref::to_cache_node(r, x.shift));
		} else if constexpr (o.has_varshift()) {
			cache.emplace(bdd_ref::to_shift_node(x, x.shift),
				      bdd_ref::to_shift_node(r, x.shift));
		} else cache.emplace(std::move(x), std::move(r));
	}

	static void update_cache(bdd_ref x, uint_t v, bdd_ref r, auto& cache) {
		if (bdd_node_table_exhausted) return;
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
		if (bdd_node_table_exhausted) return;
		if constexpr (o.has_varshift() && o.has_inv_order()) {
			auto d = std::max(x.shift, y.shift);
			cache.emplace(std::array<bdd_ref, 2>{
					      bdd_ref::to_cache_node(x, d),
					      bdd_ref::to_cache_node(y, d)},
				      bdd_ref::to_cache_node(r, d));
		} else if constexpr (o.has_varshift()) {
			uint_t d = std::min(x.shift, y.shift);
			cache.emplace(std::array<bdd_ref, 2>{
					      bdd_ref::to_shift_node(x, d),
					      bdd_ref::to_shift_node(y, d)},
				      bdd_ref::to_shift_node(r, d));
		} else cache.emplace(
			std::array<bdd_ref, 2>{std::move(x), std::move(y)},
			std::move(r));
	}

	// Canonicalize operand order of a commutative operation (sort by
	// id, then shift) so both argument orders hit one cache entry
	static void mk_order_canonical(bdd_ref& x, bdd_ref& y) {
		if constexpr (o.has_varshift())
			if (x.id == y.id && x.shift > y.shift) std::swap(x, y);
		if(x.id > y.id) std::swap(x,y);
	}

	// True iff y is x with the output inverter toggled, i.e. its
	// complement; always false without output inverters
	static bool negation_of(bdd_ref x, bdd_ref y) {
		if constexpr (o.has_inv_out()) {
			return bdd_ref::flip_out(x) == y;
		} else return false;
	}

	// Intern the decoded node n, see add(v, h, l)
	static bdd_ref add(const bdd_node_t& n) { return add(n.v, n.h, n.l); }

	// idW-bit ids address at most 2^idW entries; the node that does not
	// fit stays out of the table (see bdd_node_table_exhausted)
	static bool table_full() {
		if (V.size() < (uint64_t{1} << o.idW)) return false;
		return bdd_node_table_exhausted = true;
	}

	// Canonicalizing node constructor ("mk"): returns the unique
	// reference denoting (v ? h : l). Collapses h == l; with input
	// inverters orders the children by id, recording a swap in the
	// reference's in bit; with output inverters normalizes the stored
	// node so its low child is non-inverted, moving the complement
	// into the reference's out bit -- so a function and its
	// complement share one stored node.
	static bdd_ref add(uint_t v, bdd_ref h, bdd_ref l) {
#ifdef DEBUG
		if constexpr (o.has_varshift()) assert(v < pow(2, o.shiftW));
#endif
		if (h == l) return h;
#ifdef DEBUG
		auto p = get(l), q = get(h);
		if constexpr (!o.has_inv_in()) {
			if (!p.leaf()) assert(var_cmp(v, std::get<bdd_node_t>(p).v));
			if (!q.leaf()) assert(var_cmp(v, std::get<bdd_node_t>(q).v));
		}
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

	// Intern the canonicalized node (v, h, l) in Mn/V and return a
	// reference carrying the in/out inverter flags computed by add()
	static bdd_ref
	add_without_shift(uint_t v, const bdd_ref &h, const bdd_ref &l, bool in,
			  bool out) {
		bdd_node_t n(v, h, l);
		if (auto it = Mn.find(n); it != Mn.end())
			return bdd_ref(in, out, it->second);
		if (table_full()) return F;
		Mn.emplace(n, V.size());
		V.emplace_back(n);
		return bdd_ref(in, out, V.size() - 1);
	}

	// Shifted variant of add_without_shift: rebases the children to
	// v-relative form and interns the variable-free skeleton; the
	// variable v travels in the returned reference's shift field
	static bdd_ref
	add_with_shift(uint_t v, bdd_ref &h, bdd_ref &l, bool in, bool out) {
		h = bdd_ref::to_shift_node(h, v);
		l = bdd_ref::to_shift_node(l, v);
		node_skeleton<bdd_ref> n(h, l);
		if (auto it = Mn.find(n); it != Mn.end())
			return bdd_ref(in, out, v, it->second);
		if (table_full()) return F;
		Mn.emplace(n, V.size());
		V.emplace_back(n);
		return bdd_ref(in, out, v, V.size() - 1);
	}

	// Intern the leaf constant b and return its reference; false and
	// true map to F and T, and with output inverters an already
	// interned ~b is reused via the out bit
	static bdd_ref add(const B& b) {
		if (b == false) return F;
		if (b == true) return T;
		if (auto it = Mb.find(b); it != Mb.end()) return bdd_ref(0,0,it->second);
		else if constexpr (o.has_inv_out())
			if ((it = Mb.find(~b)) != Mb.end()) return bdd_ref(0,1,it->second);
		if (table_full()) return F;
		Mb.emplace(b, V.size());
		V.emplace_back(b);
		return bdd_ref(0, 0, V.size()-1);
	}

	// Decode a reference into the bdd value it denotes: fetch the
	// stored entry (restoring the children's absolute variables from
	// a skeleton), then apply the out inverter (complement the leaf,
	// or flip the children's out bits) and the in inverter (swap the
	// children)
	static bdd get(bdd_ref n) {
		constexpr auto get_bdd_node = [](const bdd_ref n) {
			if constexpr (o.has_varshift()) {
				const bdd_skeleton& s = V[n.idx()];
				if(s.leaf()) return bdd(std::get<B>(s));
				const auto& x = std::get<node_skeleton<bdd_ref>>(s);
				return bdd(n.shift, bdd_ref::to_bdd_node(x.h, n.shift),
					   bdd_ref::to_bdd_node(x.l, n.shift));
			} else return V[n.idx()];
		};
#ifdef DEBUG
		if constexpr (!o.has_inv_out()) assert(!n.out);
		if constexpr (!o.has_inv_in()) assert(!n.in);
#endif
		const auto& b = get_bdd_node(n);
		if constexpr (!o.has_inv_out())
			if (n.id == 0) return b;
		if (!n.out) {
			if constexpr (!o.has_inv_in()) return b;
			if(leaf(n)) return b;
			const auto &t = std::get<bdd_node_t>(b);
			return !n.in ? b : bdd(t.v, t.l, t.h);
		}
		if (leaf(n)) return bdd(~std::get<B>(b));
		const auto& t = std::get<bdd_node_t>(b);
		return !n.in ? bdd(t.v, bdd_ref::flip_out(t.h), bdd_ref::flip_out(t.l)) :
		       bdd(t.v, bdd_ref::flip_out(t.l), bdd_ref::flip_out(t.h));
	}

	// Decode a reference known to denote a leaf / a decision node
	static B get_elem(bdd_ref x) { return std::get<B>(get(x)); }
	static bdd_node_t get_node(bdd_ref x) { return std::get<bdd_node_t>(get(x)); }

	// The literal of variable |v|: positive v gives the function "v",
	// negative v its complement; registers |v| in var_dict
	static bdd_ref bit(int_t v) {
		// Avoid later name clash by adding any new variable to dictionary
		// TODO (HIGH) dropped error: var_dict's report -- bit() returns bdd_ref, not result<>, so a stale or corrupt id has no channel.
		var_dict(v>0?v:-v);
		const uint_t av = lit_var(v);
		return v > 0 ? add(av, T, F) : add(av, F, T);
	}

	// Complement: O(1) out-bit flip with output inverters, otherwise
	// a memoized recursion negating the leaves in B
	static bdd_ref bdd_not(bdd_ref x) {
		if constexpr (o.has_inv_out()) return bdd_ref::flip_out(x);
		else {
			if (x == T) return F;
			if (x == F) return T;
			if (check_cache(x, not_memo)) return x;

			const bdd& xx = get(x);
			if(xx.leaf()) {
				auto r = add(~std::get<B>(xx));
				return update_cache(x, r, not_memo), r;
			}
			const bdd_node_t &nx = std::get<bdd_node_t>(xx);
			auto r = add(nx.v, bdd_not(nx.h), bdd_not(nx.l));
			return update_cache(x, r, not_memo), r;
		}
	}

	// Conjunction with a constant of B, pushed down into the leaves
	static bdd_ref bdd_and(bdd_ref x, const B& b) {
		if (x == T) return add(b);
		if (x == F) return F;
		if (check_cache(x, add(b), and_memo)) return x;
		const bdd& xx = get(x);
		if (xx.leaf()) return add(b & std::get<B>(xx));
		const bdd_node_t &nx = std::get<bdd_node_t>(xx);
		bdd_ref y = add(nx.v, bdd_and(nx.h, b), bdd_and(nx.l, b));
#ifdef DEBUG
		if (b == true) assert(y == x);
#endif
		return update_cache(x, add(b), y, and_memo), y;
	}

	// Conjunction by Shannon expansion on the earlier top variable,
	// with terminal cases, O(1) complement detection, canonical
	// operand order and memoization
	static bdd_ref bdd_and(bdd_ref x, bdd_ref y) {
		if (x == F || y == F) return F;
		if (x == T) return y;
		if (y == T) return x;
		if (negation_of(x, y)) return F;
		mk_order_canonical(x,y);
		if (check_cache(x, y, and_memo)) return x;
		const bdd &xx = get(x), &yy = get(y);
		if (xx.leaf()) return bdd_and(y, std::get<B>(xx));
		if (yy.leaf()) return bdd_and(x, std::get<B>(yy));
		const bdd_node_t &nx = std::get<bdd_node_t>(xx);
		const bdd_node_t &ny = std::get<bdd_node_t>(yy);
		bdd_ref r;
		if (nx.v == ny.v)
			r =	add(nx.v,
				bdd_and(nx.h, ny.h),
				bdd_and(nx.l, ny.l));
		else if (var_cmp(nx.v, ny.v))
			r = add(nx.v, bdd_and(nx.h, y), bdd_and(nx.l, y));
		else r = add(ny.v, bdd_and(ny.h, x), bdd_and(ny.l, x));
		return update_cache(x, y, r, and_memo), r;
	}

	// Disjunction with a constant of B, pushed down into the leaves
	static bdd_ref bdd_or(bdd_ref x, const B& b) {
		if (x == T) return T;
		if (x == F) return add(b);
		if (check_cache(x, add(b), or_memo)) return x;
		const bdd& xx = get(x);
		if (xx.leaf()) {
			return add(b | std::get<B>(xx));
		}
		const bdd_node_t &nx = std::get<bdd_node_t>(xx);
		bdd_ref y = add(nx.v, bdd_or(nx.h, b), bdd_or(nx.l, b));
#ifdef DEBUG
		if (b == true) assert(y == T);
#endif
		return update_cache(x, add(b), y, or_memo), y;
	}

	// Disjunction: derived from bdd_and by De Morgan when output
	// inverters make complement free, otherwise the dual of bdd_and
	static bdd_ref bdd_or(bdd_ref x, bdd_ref y){
		if constexpr (o.has_inv_out())
			return bdd_ref::flip_out(
				bdd_and(bdd_ref::flip_out(x), bdd_ref::flip_out(y)));
		else {
			if (x == T || y == T) return T;
			if (x == F) return y;
			if (y == F) return x;
			if (negation_of(x, y)) return T;
			mk_order_canonical(x,y);
			if (check_cache(x, y, or_memo)) return x;
			const bdd &xx = get(x), &yy = get(y);
			if (xx.leaf()) return bdd_or(y, std::get<B>(xx));
			if (yy.leaf()) return bdd_or(x, std::get<B>(yy));
			const bdd_node_t &nx = std::get<bdd_node_t>(xx);
			const bdd_node_t &ny = std::get<bdd_node_t>(yy);
			bdd_ref r;
			if (nx.v == ny.v)
				r =	add(nx.v,
					       bdd_or(nx.h, ny.h),
					       bdd_or(nx.l, ny.l));
			else if (var_cmp(nx.v, ny.v))
				r = add(nx.v, bdd_or(nx.h, y), bdd_or(nx.l, y));
			else r = add(ny.v, bdd_or(ny.h, x), bdd_or(ny.l, x));
			return update_cache(x, y, r, or_memo), r;
		}
	}

	// Existential quantification of variable v: the v node is
	// replaced by the disjunction of its branches; memoized
	static bdd_ref ex(bdd_ref x, uint_t v) {
		if (check_cache(x, v, ex_memo)) return x;
		const bdd &xx = get(x);
		if (xx.leaf()) return x;
		const bdd_node_t &nx = std::get<bdd_node_t>(xx);
		bdd_ref r;
		if (var_cmp(nx.v, v)) r = add(nx.v, ex(nx.h, v), ex(nx.l, v));
		else if (var_cmp(v, nx.v)) r = x;
		else r = bdd_or(nx.h, nx.l);
		update_cache(x, v, r, ex_memo);
		return r;
	}

	// Universal quantification of variable v: the v node is replaced
	// by the conjunction of its branches; memoized
	static bdd_ref all(bdd_ref x, uint_t v) {
		if (check_cache(x, v, all_memo)) return x;
		const bdd &xx = get(x);
		if (xx.leaf()) return x;
		const bdd_node_t &nx = std::get<bdd_node_t>(xx);
		bdd_ref r;
		if (var_cmp(nx.v, v)) r = add(nx.v, all(nx.h, v), all(nx.l, v));
		else if (var_cmp(v, nx.v)) r = x;
		else r = bdd_and(nx.h, nx.l);
		update_cache(x, v, r, all_memo);
		return r;
	}

	// TODO (MEDIUM) memoise get_uelim and get_eelim, as BDD libraries do.
	// Value of x universally quantified over all of its variables:
	// the conjunction of all leaf constants (short-circuits at zero)
	static B get_uelim(bdd_ref x) {
		const bdd &xx = get(x);
		if (xx.leaf()) return std::get<B>(xx);
		const bdd_node_t &nx = std::get<bdd_node_t>(xx);
		if (B r = get_uelim(nx.h); r == false) return r;
		else return r & get_uelim(nx.l);
	}

	// Value of x existentially quantified over all of its variables:
	// the disjunction of all leaf constants (short-circuits at one)
	static B get_eelim(bdd_ref x) {
		const bdd &xx = get(x);
		if (xx.leaf()) return std::get<B>(xx);
		const bdd_node_t &nx = std::get<bdd_node_t>(xx);
		if (B r = get_eelim(nx.h); r == true) return r;
		else return r | get_eelim(nx.l);
	}

	// Substitute the function `with` for variable v: at the v node
	// returns ite(with, high, low)
	static bdd_ref subst(bdd_ref x, uint_t v, bdd_ref with) {
		const bdd& xx = get(x);
		if (xx.leaf()) return x;
		const bdd_node_t& nx = std::get<bdd_node_t>(xx);
		if (var_cmp(nx.v, v))
			return add(nx.v, subst(nx.h, v, with), subst(nx.l, v, with));
		if (var_cmp(v, nx.v)) return x;
		return ite(with, nx.h, nx.l);
	}

	// Restrict v := 0 (the low cofactor with respect to v)
	static bdd_ref sub0(bdd_ref x, uint_t v) {
		const bdd &xx = get(x);
		if (xx.leaf()) return x;
		const bdd_node_t &nx = std::get<bdd_node_t>(xx);
		if (var_cmp(nx.v, v)) return add(nx.v, sub0(nx.h, v), sub0(nx.l, v));
		if (var_cmp(v, nx.v)) return x;
		return nx.l;

	}

	// Restrict v := 1 (the high cofactor with respect to v)
	static bdd_ref sub1(bdd_ref x, uint_t v) {
		const bdd &xx = get(x);
		if (xx.leaf()) return x;
		const bdd_node_t &nx = std::get<bdd_node_t>(xx);
		if (var_cmp(nx.v, v)) return add(nx.v, sub1(nx.h, v), sub1(nx.l, v));
		if (var_cmp(v, nx.v)) return x;
		return nx.h;
	}

	// Enumerate the DNF of x: for every path to a nonzero leaf, call
	// f with the leaf constant and the path's literals (+var for the
	// high branch, -var for the low). Stops and returns false as
	// soon as f does; v is the caller-supplied (normally empty) path
	// accumulator
	static bool dnf(bdd_ref x, std::vector<int_t>& v,
		std::function<bool(const std::pair<B, std::vector<int_t>>&)> f)
	{
		const bdd& xx = get(x);
		if (xx.leaf()) {
			if (!(std::get<B>(xx) == false))
				return f({std::get<B>(xx), v});
			return true;
		}
		const bdd_node_t& n = std::get<bdd_node_t>(xx);
		// Literal indices are non-negative; the sign carries the polarity.
		v.push_back(signed_lit(n.v, false));
		if (!dnf(n.h, v, f)) return false;
		v.back() = signed_lit(n.v, true);
		if (!dnf(n.l, v, f)) return false;
		v.pop_back();
		return true;
	}

	// Collect variables of x into s; a subtree whose root variable is
	// already in s is not descended
	static void get_vars(bdd_ref x, std::set<int_t>& s) {
		const bdd& xx = get(x);
		if (xx.leaf()) return;
		const bdd_node_t& n = std::get<bdd_node_t>(xx);
		// Variable indices are non-negative.
		const int_t vi = signed_lit(n.v, false);
		if (s.find(vi) != s.end()) return;
		s.insert(vi), get_vars(n.h, s), get_vars(n.l, s);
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
		if (leaf(x)) return x;
		const bdd_node_t& n = get_node(x);
		bdd_ref a = compose(n.h, m), b = compose(n.l, m);
		if (auto it = m.find((int_t) n.v); it == m.end())
			return ite(add(n.v, T, F), a, b);
		else return ite(it->second, a, b);
	}

	// Evaluate x to a constant of B under the total assignment m;
	// m must include all vars in x, otherwise use compose()
	static B eval(bdd_ref x, const std::map<int_t, B>& m) {
		if (leaf(x)) return get_elem(x);
		const bdd_node_t& n = get_node(x);
		B a = eval(n.h, m), b = eval(n.l, m);
		auto it = m.find((int_t) n.v);
		assert(it != m.end());
		return (it->second & a) | (~it->second & b);
	}

	// remove the leftmost single clause in the bdd
	static bdd_ref rm_clause(bdd_ref x) {
		if (leaf(x)) return F;
		const bdd_node_t& n = get_node(x);
		if (n.l == F) return add(n.v, rm_clause(n.h), F);
		if (leaf(n.h)) return add(n.v, n.h, rm_clause(n.l));
		return add(n.v, rm_clause(n.h), n.l);
	}

	// remove all except a single clause in the bdd
	static bdd_ref rm_all_except_one_clause(bdd_ref x) {
		if (leaf(x)) return F;
		const bdd_node_t& n = get_node(x);
		if (n.h == T) return add(n.v, T, F);
		if (n.l == T) return add(n.v, F, T);
		if (n.h == F) return add(n.v, F, rm_all_except_one_clause(n.l));
		return add(n.v, rm_all_except_one_clause(n.h), F);
	}

	// remove half of all clauses in the bdd on average
	// by simply returning the high node
	static bdd_ref rm_half_clauses(bdd_ref x) {
		if (leaf(x)) return F;
		const bdd_node_t& n = get_node(x);
		if (n.l == F) return add(n.v, rm_half_clauses(n.h), n.l);
		return add(n.v, n.h, F);
	}

	// Highest variable index in x; 0 for a leaf
	static uint_t highest_var(bdd_ref x) {
		const bdd& xx = get(x);
		if (xx.leaf()) return 0;
		const bdd_node_t& n = std::get<bdd_node_t>(xx);
		return std::max(n.v, std::max(highest_var(n.h), highest_var(n.l)));
	}

	// Conjoin x with the positive literal of a variable not present in
	// x (one past its highest, or past its top variable with INV_ORDER;
	// variable 1 for a leaf)
	static bdd_ref split_clause(bdd_ref x) {
		if constexpr (!o.has_inv_order()) {
			// First variable is smallest; the new variable's index is non-negative.
			if(leaf(x)) return bdd_and(x, bit(1));
			return bdd_and(x, bit(signed_lit(highest_var(x) + 1, false)));
		} else {
			// First variable is highest; the new variable's index is non-negative.
			if(leaf(x)) return bdd_and(x, bit(1));
			const bdd_node_t& n = get_node(x);
			return bdd_and(x, bit(signed_lit(n.v + 1, false)));
		}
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

template<typename B, bdd_options o>
bool(*bdd<B, o>::var_cmp)(uint_t, uint_t) = [](uint_t vl, uint_t vr){
	if constexpr (!o.has_inv_order()) return vl < vr;
	else return vl > vr;
};

/* A direct-mapped memo: a key has one slot and a newer entry replaces it, so
 * a result may be recomputed but is never misread. Doubles once half its
 * slots are used, up to 2^max_bits; find and end follow std::unordered_map.
 */
template<typename K, typename V, size_t max_bits = 22>
class bdd_cache {
public:
	using value_type = std::pair<K, V>;

	const value_type* find(const K& k) const {
		if (slots.empty()) return nullptr;
		const slot& s = slots[index(k)];
		return s.used && s.kv.first == k ? &s.kv : nullptr;
	}
	static constexpr const value_type* end() { return nullptr; }

	void emplace(const K& k, const V& v) {
		if (slots.empty() || (2 * used >= slots.size() && bits < max_bits))
			grow();
		slot& s = slots[index(k)];
		used += !s.used;
		s = { { k, v }, true };
	}

	size_t size() const { return used; }

private:
	struct slot {
		value_type kv{};
		bool used = false;
	};
	std::vector<slot> slots;
	size_t bits = 0, used = 0;

	// The product's high bits: the pair hashes' low bits are weak.
	size_t index(const K& k) const {
		return static_cast<size_t>((static_cast<uint64_t>(std::hash<K>{}(k))
			* 0x9E3779B97F4A7C15ull) >> (64 - bits));
	}

	void grow() {
		bits = slots.empty() ? std::min<size_t>(12, max_bits) : bits + 1;
		std::vector<slot> old = std::exchange(slots,
			std::vector<slot>(size_t{ 1 } << bits));
		used = 0;
		for (const slot& s : old) if (s.used) emplace(s.kv.first, s.kv.second);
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
	void grow() {
		const std::vector<uint64_t> old = std::exchange(slots,
			std::vector<uint64_t>(size_t{ 1 } << ++bits));
		for (const uint64_t s : old) if (s) {
			const size_t idx = static_cast<size_t>((s & index_mask) - 1);
			place(mix(nodes[idx]), idx);
		}
	}
};

/* The node cap of a universe with NODE_CAP; a universe without it has
 * neither member.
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
};

/* Specialization of the BDD engine for the two-element algebra Bool:
 * a classical BDD. The only constants are T and F, held as sentinel
 * universe entries (see create_universe(Bool)), so a bdd value IS a
 * decision node (no variant, no Mb leaf map) and leaf(ref) is an id
 * test. Members not commented here follow the contracts documented on
 * the primary template above. Additions over the primary template:
 * the exclusive or bdd_xor with its xor_memo cache, the n-ary
 * conjunction bdd_and_many with its am_* machinery and the
 * and_many_memo cache, the relational product and_exists with its
 * and_ex_memo cache, and the node cap (NODE_CAP, see bdd_node_cap). Its
 * operation memos are direct-mapped (bdd_cache) and its unique table open
 * addressed (bdd_unique_table).
 */

template<bdd_options o>
struct bdd<Bool, o> : bdd_node<bdd_reference<o.has_varshift(), o.has_inv_order(), o.idW, o.shiftW>>,
		      bdd_node_cap<o> {
	using bdd_ref = bdd_reference<o.has_varshift(), o.has_inv_order(), o.idW, o.shiftW>;
	typedef bdd_node<bdd_ref> bdd_node_t;

	bdd(uint_t v, bdd_ref h, bdd_ref l) : bdd_node_t(v, h, l) {}
	explicit bdd(const auto& n) : bdd_node_t(n) {}
	struct initializer { initializer(); };

	inline static std::conditional<o.has_varshift(),
		std::vector<node_skeleton<bdd_ref>>, std::vector<bdd>>::type V;
	// An entry's index plus one is at most 2^idW, so it fits idW + 1 bits.
	inline static bdd_unique_table<std::conditional_t<o.has_varshift(),
		node_skeleton<bdd_ref>, bdd_node_t>, decltype(V), o.idW + 1u> Mn{ V };
	inline static bdd_ref T, F;
	inline static initializer I;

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

	// With a full table, or a reached node cap, every memoized operation
	// answers F at once: the result is unknown anyway, and without memo
	// writes the recursion would otherwise not be bounded by the memos.
	static bool memos_off() {
		if constexpr (o.has_node_cap())
			return bdd_node_table_exhausted
				|| bdd::node_cap_reached;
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

	// idW-bit ids address at most 2^idW entries; the node that does not
	// fit stays out of the table (see bdd_node_table_exhausted)
	static bool table_full() {
		if (V.size() < (uint64_t{1} << o.idW)) return false;
		return bdd_node_table_exhausted = true;
	}

	// With NODE_CAP, a universe of node_cap entries takes no more nodes
	// (see bdd_node_cap)
	static bool cap_reached() {
		if constexpr (o.has_node_cap()) {
			if (V.size() < bdd::node_cap) return false;
			return bdd::node_cap_reached = true;
		} else return false;
	}

	static bdd_ref add(uint_t v, bdd_ref h, bdd_ref l) {
#ifdef DEBUG
		if constexpr (o.has_varshift()) assert(v < pow(2, o.shiftW));
#endif
		if (h == l) return h;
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
		Mn.emplace(n, V.size());
		V.emplace_back(n);
		return bdd_ref(in, out, V.size() - 1);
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
		Mn.emplace(n, V.size());
		V.emplace_back(n);
		return bdd_ref(in, out, v, V.size() - 1);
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

	static bdd_ref bdd_and(bdd_ref x, bdd_ref y) {
		if (x == F || y == F) return F;
		if (x == T) return y;
		if (y == T) return x;
		if (negation_of(x, y)) return F;
		mk_order_canonical(x,y);
		if (check_cache(x, y, and_memo)) return x;
		const bdd &nx = get(x), &ny = get(y);
		bdd_ref r;
		if (nx.v == ny.v)
			r =	add(nx.v,
				       bdd_and(nx.h, ny.h),
				       bdd_and(nx.l, ny.l));
		else if (var_cmp(nx.v, ny.v))
			r = add(nx.v, bdd_and(nx.h, y), bdd_and(nx.l, y));
		else r = add(ny.v, bdd_and(ny.h, x), bdd_and(ny.l, x));
		return update_cache(x, y, r, and_memo), r;
	}

	// Exclusive or, expanded like bdd_and. With output inverters
	// x ⊕ ¬y = ¬(x ⊕ y), so the operands' complements leave the cache key
	// and one entry serves all four sign combinations.
	static bdd_ref bdd_xor(bdd_ref x, bdd_ref y) {
		if (x == F) return y;
		if (y == F) return x;
		if (x == T) return bdd_not(y);
		if (y == T) return bdd_not(x);
		if (x == y) return F;
		if (negation_of(x, y)) return T;
		if constexpr (o.has_inv_out())
			if (x.out || y.out) {
				const bdd_ref r = bdd_xor(
					x.out ? bdd_ref::flip_out(x) : x,
					y.out ? bdd_ref::flip_out(y) : y);
				return x.out == y.out ? r : bdd_ref::flip_out(r);
			}
		mk_order_canonical(x, y);
		if (check_cache(x, y, xor_memo)) return x;
		const bdd &nx = get(x), &ny = get(y);
		bdd_ref r;
		if (nx.v == ny.v)
			r = add(nx.v, bdd_xor(nx.h, ny.h), bdd_xor(nx.l, ny.l));
		else if (var_cmp(nx.v, ny.v))
			r = add(nx.v, bdd_xor(nx.h, y), bdd_xor(nx.l, y));
		else r = add(ny.v, bdd_xor(ny.h, x), bdd_xor(ny.l, x));
		return update_cache(x, y, r, xor_memo), r;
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
		if (low_false) return high_false ? res = F, 1 : 2;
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
			if (bdd::node_cap_reached) return F;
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
		if (!memos_off()) and_many_memo.emplace(v, r);
		return r;
	}


	static bdd_ref bdd_or(bdd_ref x, bdd_ref y){
		if constexpr (o.has_inv_out())
			return bdd_ref::flip_out(
				bdd_and(bdd_ref::flip_out(x), bdd_ref::flip_out(y)));
		else {
			if (x == T || y == T) return T;
			if (x == F) return y;
			if (y == F) return x;
			if (negation_of(x, y)) return T;
			mk_order_canonical(x,y);
			if (check_cache(x, y, or_memo)) return x;
			const bdd &nx = get(x), &ny = get(y);
			bdd_ref r;
			if (nx.v == ny.v)
				r =	add(nx.v,
					       bdd_or(nx.h, ny.h),
					       bdd_or(nx.l, ny.l));
			else if (var_cmp(nx.v, ny.v))
				r = add(nx.v, bdd_or(nx.h, y), bdd_or(nx.l, y));
			else r = add(ny.v, bdd_or(ny.h, x), bdd_or(ny.l, x));
			return update_cache(x, y, r, or_memo), r;
		}
	}

	// Existential quantification; unlike the primary template it is
	// derived from all() by De Morgan when output inverters make
	// complement free
	static bdd_ref ex(bdd_ref x, uint_t v) {
		if constexpr (o.has_inv_out())
			return bdd_ref::flip_out(all(bdd_ref::flip_out(x), v));
		else {
			if (check_cache(x, v, ex_memo)) return x;
			if (leaf(x)) return x;
			const bdd &nx = get(x);
			bdd_ref r;
			if (var_cmp(nx.v, v)) r = add(nx.v, ex(nx.h, v), ex(nx.l, v));
			else if (var_cmp(v, nx.v)) r = x;
			else r = bdd_or(nx.h, nx.l);
			update_cache(x, v, r, ex_memo);
			return r;
		}
	}

	static bdd_ref all(bdd_ref x, uint_t v) {
		if (check_cache(x, v, all_memo)) return x;
		if (leaf(x)) return x;
		const bdd &nx = get(x);
		bdd_ref r;
		if (var_cmp(nx.v, v)) r = add(nx.v, all(nx.h, v), all(nx.l, v));
		else if (var_cmp(v, nx.v)) r = x;
		else r = bdd_and(nx.h, nx.l);
		update_cache(x, v, r, all_memo);
		return r;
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
		const bdd& xx = get(x);
		if (xx.leaf()) return x;
		const bdd_node_t& nx = std::get<bdd_node_t>(xx);
		if (var_cmp(nx.v, v))
			return add(nx.v, subst(nx.h, v, with), subst(nx.l, v, with));
		if (var_cmp(v, nx.v)) return x;
		return ite(with, nx.h, nx.l);
	}

	static bdd_ref sub0(bdd_ref x, uint_t v) {
		if (leaf(x)) return x;
		const bdd &nx = get(x);
		if (var_cmp(nx.v, v)) return add(nx.v, sub0(nx.h, v), sub0(nx.l, v));
		if (var_cmp(v, nx.v)) return x;
		return nx.l;
	}

	static bdd_ref sub1(bdd_ref x, uint_t v) {
		if (leaf(x)) return x;
		const bdd &nx = get(x);
		if (var_cmp(nx.v, v)) return add(nx.v, sub1(nx.h, v), sub1(nx.l, v));
		if (var_cmp(v, nx.v)) return x;
		return nx.h;
	}

	static bool dnf(bdd_ref x, std::vector<int_t>& v,
		std::function<bool(const std::pair<Bool, std::vector<int_t>>&)>
									f)
	{
		if (x == F) return true;
		if (x == T) return f({Bool(true), v});
		const bdd& n = get(x);
		// Literal indices are non-negative; the sign carries the polarity.
		v.push_back(signed_lit(n.v, false));
		if (!dnf(n.h, v, f)) return false;
		v.back() = signed_lit(n.v, true);
		if (!dnf(n.l, v, f)) return false;
		v.pop_back();
		return true;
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

	static bdd_ref compose(bdd_ref x, const std::map<int_t, bdd_ref>& m) {
		if (leaf(x)) return x;
		const bdd_node_t& n = get(x);
		bdd_ref a = compose(n.h, m), b = compose(n.l, m);
		if (auto it = m.find(static_cast<int_t>(n.v)); it == m.end())
			return ite(add(n.v, T, F), a, b);
		else return ite(it->second, a, b);
	}

	// Follow the branches m selects down to a leaf; m must include
	// every variable on that path, otherwise use compose()
	static Bool eval(bdd_ref x, const std::map<int_t, Bool>& m) {
		while (!leaf(x)) {
			const bdd_node_t& n = get(x);
			auto it = m.find(static_cast<int_t>(n.v));
			assert(it != m.end());
			x = it->second == true ? n.h : n.l;
		}
		return Bool(x == T);
	}

	// remove the leftmost single clause in the bdd
	static bdd_ref rm_clause(bdd_ref x) {
		if (leaf(x)) return F;
		const bdd& n = get(x);
		if (n.l == F) return add(n.v, rm_clause(n.h), F);
		if (leaf(n.h)) return add(n.v, n.h, rm_clause(n.l));
		return add(n.v, rm_clause(n.h), n.l);
	}

	// remove all except a single clause in the bdd
	static bdd_ref rm_all_except_one_clause(bdd_ref x) {
		if (leaf(x)) return F;
		const bdd& n = get(x);
		if (n.h == T) return add(n.v, T, F);
		if (n.l == T) return add(n.v, F, T);
		if (n.h == F) return add(n.v, F, rm_all_except_one_clause(n.l));
		return add(n.v, rm_all_except_one_clause(n.h), F);
	}

	// remove half of all clauses in the bdd on average
	// by simply returning the high node
	static bdd_ref rm_half_clauses(bdd_ref x) {
		if (leaf(x)) return F;
		const bdd& n = get(x);
		if (n.l == F) return add(n.v, rm_half_clauses(n.h), n.l);
		return add(n.v, n.h, F);
	}

	// Highest variable index in x; 0 for a leaf
	static uint_t highest_var(bdd_ref x) {
		if (leaf(x)) return 0;
		const bdd& n = get(x);
		return std::max(n.v, std::max(highest_var(n.h), highest_var(n.l)));
	}

	// Conjoin x with the positive literal of a variable not present in
	// x (one past its highest, or past its top variable with INV_ORDER;
	// variable 1 for a leaf)
	static bdd_ref split_clause(bdd_ref x) {
		if constexpr (!o.has_inv_order()) {
			// First variable is smallest; the new variable's index is non-negative.
			if(leaf(x)) return bdd_and(x, bit(1));
			return bdd_and(x, bit(signed_lit(highest_var(x) + 1, false)));
		} else {
			// First variable is highest; the new variable's index is non-negative.
			if(leaf(x)) return bdd_and(x, bit(1));
			const bdd& n = get(x);
			return bdd_and(x, bit(signed_lit(n.v + 1, false)));
		}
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
