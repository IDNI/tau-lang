/**
 * @file tau_bdd.h
 * @brief Tau term BDD (Binary Decision Diagram) with output-inverter support.
 *
 * Provides `tau_bdd_node`, `tau_bdd_ref`, `tau_term_bdd`, and
 * `tau_term_bdd_handle` — a BDD data structure whose variables are Tau tree
 * references rather than integer ids.  Supports output inverters to halve
 * node counts and caching (enabled with `TAU_CACHE`).
 */

// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef TAU_TAU_BDD_H
#define TAU_TAU_BDD_H

#include <optional>

#include "tau_tree.h"

namespace idni::tau_lang {

/**
 * @brief BDD node keyed by a Tau tree reference with per-edge inversion flags.
 *
 * Stores the variable (`v`, or the Tau term of a leaf) and three bits:
 * `inv_v` says the two children are stored swapped, and `inv_h` / `inv_l`
 * invert the edge to the stored high / low child.
 *
 * @tparam node Tree node type.
 */
template <NodeType node>
struct tau_bdd_node {
	tref v = nullptr;     ///< Variable (Tau tree reference).
	bool inv_v : 1 = false; ///< The two children are stored swapped.
	bool inv_h : 1 = false; ///< Invert the edge to the stored high child.
	bool inv_l : 1 = false; ///< Invert the edge to the stored low child.
	/// The 64-bit hash of the variable and the flags, computed once.
	/// portable_hash reads it, so the BDD order is the same on every
	/// platform (std::hash keeps 32 bits on wasm32). The fields are set
	/// only by the constructors.
	std::uint64_t hash = 0;

	/** @brief Construct a node for @p _v with every flag clear. */
	explicit tau_bdd_node(tref _v) : v(_v), hash(hash_of(_v, 0, 0, 0)) {}
	/** @brief Construct with all inversion flags explicit. */
	tau_bdd_node(tref _v, bool _inv_v, bool _inv_h, bool _inv_l)
		: v(_v), inv_v(_inv_v), inv_h(_inv_h), inv_l(_inv_l),
			hash(hash_of(_v, _inv_v, _inv_h, _inv_l)) {}

	/** @brief The hash of a node: the subtree of @p v without its sibling,
	 * as hash_lcrs_tref mixes it but in 64 bits, then the flags. */
	static std::uint64_t hash_of(tref v, bool iv, bool ih, bool il) {
		std::uint64_t vh = 0;
		if (v) {
			const auto& n = lcrs_tree<node>::get(v);
			const std::uint64_t hl = n.l == nullptr
				? 0 : lcrs_tree<node>::get(n.l).hash;
			if constexpr (requires { n.value.hash; })
				idni::hash_combine(vh, n.value.hash, hl);
			else idni::hash_combine(vh, n.value, hl);
		}
		std::uint64_t seed = 0;
		idni::hash_combine(seed, vh, iv, ih, il);
		return seed;
	}

	/** @brief Equality comparison. */
	bool operator==(const tau_bdd_node& other) const;
	/** @brief Inequality comparison. */
	bool operator!=(const tau_bdd_node& other) const;
	/** @brief Ordering (for use in maps/sets): by variable, then flags. */
	bool operator<(const tau_bdd_node& other) const;
};

/**
 * @brief Reference into the Tau BDD universe with an optional output inverter.
 *
 * Pairs a `tref` (the BDD node in the hash-cons store) with an `inv` bit.
 * Setting `inv = true` is equivalent to prepending a NOT gate on the output.
 *
 * @tparam node Tree node type.
 */
template <NodeType node>
struct tau_bdd_ref {
	tref b = nullptr; ///< BDD node reference.
	bool inv = false; ///< Output-inversion flag.

	/** @brief Default-construct a null reference (no BDD). */
	tau_bdd_ref() {}
	/** @brief Construct from node @p _b with inversion @p _inv. */
	tau_bdd_ref(tref _b, bool _inv) : b(_b), inv(_inv) {}

	/** @brief Equality comparison. */
	bool operator==(const tau_bdd_ref& other) const;
	/** @brief Inequality comparison. */
	bool operator!=(const tau_bdd_ref& other) const;
	/** @brief Ordering (for use in maps/sets). */
	bool operator<(const tau_bdd_ref& other) const;
};

/**
 * @brief BDD whose variables are Tau tree references.
 *
 * Each node stores a `tau_bdd_node` (variable + three inversion bits) and
 * two child tree references (`high` / `low`) inside a `bintree`.  The variable
 * ordering is explicit: each `tref` variable maps to an integer rank via an
 * `order` map; smaller rank = higher in the diagram.
 *
 * @tparam node Tree node type.
 */
template <NodeType node>
struct tau_term_bdd : bintree<tau_bdd_node<node>> {
	/** @brief Variable ordering: each Tau-tree variable → integer rank. */
	using order = subtree_unordered_map<node, int_t>;
	using ref = tau_bdd_ref<node>;              ///< @brief BDD reference (node + inversion).
	using refs = std::vector<ref>;              ///< @brief Vector of BDD references.
	using bdd_node = tau_bdd_node<node>;        ///< @brief BDD node type.

	/** @brief Construct from a BDD node and high/low child tree references. */
	tau_term_bdd(bdd_node v, tref h, tref l) : bintree<bdd_node>(v, h, l) {}

	enum Quantifier {ex, all}; ///< @brief Quantifier kinds for `bdd_quant`.
	static ref T, F; ///< @brief Canonical true and false references.

	/**
	 * @brief Insert every Tau tree reference held by the BDD universe
	 * into @p keep.
	 *
	 * Each interned `tau_bdd_node` stores its variable as a raw Tau
	 * `tref` (`v`), and this BDD store is never swept by
	 * `bintree<node>::gc()` — so those variables (and, transitively,
	 * their subtrees, e.g. the cached free-vars vectors) must be pinned
	 * whenever the Tau tree is collected. Under `TAU_CACHE`, `last_order`'s
	 * keys are pinned here too: they are not swept from `ex_memo` /
	 * `quant_memo` (see `prune_caches`), only pruned, so `last_order` must
	 * keep matching whatever order the caller passes or the very next
	 * `sync_order_cache()` call would clear all five tables anyway.
	 * @param keep Set of Tau tree nodes to preserve across gc.
	 */
	static void collect_live_refs(std::unordered_set<tref>& keep);

	using quants  = std::vector<std::pair<tref, Quantifier>>; ///< @brief Quantifier list.
	using subs_t  = std::vector<std::pair<tref, ref>>;        ///< @brief Substitution list.

#ifdef TAU_CACHE
	/// (x, y) -> x AND y.
	using cache_and_t      = std::unordered_map<std::array<ref, 2>, ref>;
	/// Conjuncts -> their AND.
	using cache_and_many_t = std::unordered_map<refs, ref>;
	/// Variables -> (x -> ex x).
	using cache_ex_t       = std::map<trefs, std::unordered_map<ref, ref>>;
	/// Prefix -> (x -> quantified x).
	using cache_quant_t    = std::map<quants, std::unordered_map<ref, ref>>;
	/// (f, g, h) -> ite.
	using cache_ite_t      = std::unordered_map<std::array<ref, 3>, ref>;

	static cache_and_t      and_memo;       ///< @brief Memoisation table for AND.
	static cache_and_many_t and_many_memo;  ///< @brief Memoisation table for AND-many.
	/// The entries of and_many_memo by the first element of their key: a key
	/// that is a subset of a worklist starts with one of its elements.
	using and_many_firsts_t = std::unordered_map<ref,
		std::vector<const typename cache_and_many_t::value_type*>>;
	static and_many_firsts_t and_many_firsts; ///< @brief Index of and_many_memo's entries.
	static size_t and_many_indexed; ///< @brief How many keys and_many_firsts holds.
	static cache_ex_t       ex_memo;        ///< @brief Memoisation table for existential quantification.
	static cache_quant_t    quant_memo;     ///< @brief Memoisation table for general quantification.
	static cache_ite_t      ite_memo;       ///< @brief Memoisation table for if-then-else.

	/** @brief Clear all memoisation caches. */
	static void clear_caches();

	/**
	 * @brief Drop every `ex_memo` / `quant_memo` entry whose key
	 * references a Tau tref absent from @p kept.
	 *
	 * Registered as a `bintree<node>::gc_callback` (see
	 * `sync_order_cache`), so it runs only when the Tau-tree sweep
	 * actually happened and @p kept is the authoritative survivor set.
	 * `and_memo`, `and_many_memo` and `ite_memo` hold no Tau trefs (their
	 * keys/values are BDD-store refs) and are therefore left untouched.
	 * Entries are erased by iterator only — never by key, which would
	 * invoke `ex_memo` / `quant_memo`'s pointer-comparing `std::less` on
	 * a tref that may already be dangling.
	 * @param kept Tau trefs that survived the sweep.
	 */
	static void prune_caches(const std::unordered_set<tref>& kept);

	// The memo tables are keyed by BDD refs alone, not by order, so a
	// cached entry is only valid under the order it was computed with.
	// bdd_and, bdd_and_many, bdd_ite, bdd_ex and bdd_quant call
	// sync_order_cache() first, which clears all five tables when the order
	// differs from last_order.
	static order last_order;      ///< @brief Order the memo caches were last populated under.
	static bool  has_last_order;  ///< @brief Whether `last_order` holds a valid previous order.

	/** @brief Clear all memoisation caches if @p o differs from the order last
	 *  seen at a public entry point. The first call also registers
	 *  prune_caches as a tree gc callback and clear_caches as a reset hook. */
	static void sync_order_cache(const order& o);
#endif

	/** @brief Canonicalise the pair @p x, @p y so @p x ≤ @p y (ref order). */
	static void make_canonical(ref& x, ref& y);
	/** @brief Return `true` if variable @p x has lower rank than @p y under
	 *  @p o; `false` when either is not in @p o. */
	static bool less_then(tref x, tref y, const order& o);

	/** @brief Canonically insert the decision node (@p v, @p h, @p l) into the
	 *  universe; @p h itself when @p h == @p l. */
	static ref add(tref v, ref h, ref l);
	/** @brief Canonically insert the leaf for Tau term @p leaf: T for `1`, F
	 *  for `0`, an inverted leaf for a negation, else a plain leaf. */
	static ref add(tref leaf);
	/** @brief Return the variable of reference @p x; for a leaf, its Tau term
	 *  (negated when @p x is inverted). */
	static tref get_var(ref x);
	/** @brief Return the high child of reference @p x when @p high is
	 *  true, its low child otherwise. */
	static ref child(ref x, bool high);
	/** @brief Return the high child of reference @p x. */
	static ref get_high(ref x) { return child(x, true); }
	/** @brief Return the low child of reference @p x. */
	static ref get_low(ref x) { return child(x, false); }
	/** @brief Return `true` if @p l is T, F or a leaf (a node without children). */
	static bool leaf(ref l);

	/** @brief Build a BDD for Tau term @p f using variable order @p o: the
	 *  subterms in @p o are decision variables, any other atom a leaf. */
	static ref build_bdd(tref f, const order& o);
	/**
	 * @brief build_bdd with @p memo holding the BDD of every subterm already
	 * built under @p o, so a subterm shared by several parents is built once.
	 */
	static ref build_bdd(tref f, const order& o, std::unordered_map<tref, ref>& memo);
	/** @brief One step of build_bdd; recurses through the memoized overload. */
	static ref build_bdd_step(tref f, const order& o, std::unordered_map<tref, ref>& memo);
	/** @brief Build a single-bit BDD for variable @p v. */
	static ref from_bit(tref v);

	/** @brief AND of @p x with the Tau term @p y, conjoined into every leaf of
	 *  @p x (@p y is not a decision variable). */
	static ref bdd_and(ref x, tref y);
	/** @brief AND of two BDD references @p x and @p y under order @p o. */
	static ref bdd_and(ref x, ref y, const order& o);
	/** @brief OR of @p x and @p y under @p o. */
	static ref bdd_or(ref x, ref y, const order& o);
	/** @brief NOT of @p x (flips the output inverter). */
	static ref bdd_not(ref x);

	/** @brief Existentially quantify variables @p v from @p x under @p o.
	 *  @p v is taken by value: the implementation sorts it, and callers
	 *  (including tau_term_bdd_handle::bdd_ex) hold it by const reference. */
	static ref bdd_ex(ref x, trefs v, const order& o);
	/** @brief Universally quantify variables @p v from @p x under @p o, as
	 *  `!ex v !x`. */
	static ref bdd_all(ref x, trefs v, const order& o);
	/** @brief Apply a sequence of mixed quantifiers @p v to @p x under @p o.
	 *  @p v lists the prefix outermost first; its variables must be in
	 *  strictly decreasing rank under @p o (DBG-asserted). */
	static ref bdd_quant(ref x, const quants& v, const order& o);

	/** @brief AND of all references in @p v under @p o. */
	static ref bdd_and_many(refs v, const order& o);
	/** @brief OR of all references in @p v under @p o. */
	static ref bdd_or_many(refs v, const order& o);

	/** @brief If-then-else of three BDD references under @p o. */
	static ref bdd_ite(ref f, ref g, ref h, const order& o);

	/** @brief Replace variable @p xi with @p g in @p x. */
	static ref bdd_compose(ref x, tref xi, ref g, const order& o);
	/** @brief Apply multiple simultaneous variable substitutions @p subs. */
	static ref bdd_compose(ref x, subs_t subs, const order& o);

	/** @brief Convert BDD reference @p x to a Tau term of type @p term_type,
	 *  as nested `v & high | v' & low`. */
	static tref to_tau_term(ref x, size_t term_type);

private:
	/**
	 * @brief Ordering for and-many worklists: compares with the inverter
	 * flag stripped, so a reference and its complement sort adjacently
	 * (letting am_sort spot x AND x' = F); ties on the underlying node
	 * fall back to the full comparison including the flag.
	 */
	static constexpr auto am_cmp = [](ref x, ref y) {
		bool s = x < y;
		x.inv = false, y.inv = false;
		return x < y ? true : x == y ? s : false;
	};
	// Memoised worker for bdd_and_many(refs, const order&): always
	// memoizes the recursion within one top-level call, same pattern as
	// bdd_and/bdd_ite/bdd_ex/bdd_quant's workers above.
	static ref bdd_and_many(refs v, const order& o,
		std::unordered_map<refs, ref>& memo);
	/**
	 * @brief One Shannon-expansion step of the and-many recursion.
	 *
	 * Picks @p m, the order-smallest decision variable among the
	 * non-leaf conjuncts of @p v, and cofactors every conjunct on it
	 * into the high worklist @p h and low worklist @p l (both am_sort
	 * canonicalised; conjuncts common to both are ANDed once via the
	 * memoised recursion and re-inserted).
	 *
	 * @return Code telling the caller how to finish:
	 * - 0: recurse on both @p h and @p l, result is add(m, high, low);
	 * - 1: done, the final result is already in @p res (F on a
	 *   contradiction, or the AND of the leaf values when no conjunct
	 *   has a decision variable);
	 * - 2: the low cofactor collapsed to F, recurse on @p h only,
	 *   result is add(m, high, F);
	 * - 3: the high cofactor collapsed to F, recurse on @p l only,
	 *   result is add(m, F, low).
	 */
	static size_t bdd_and_many_iter(const refs& v, refs& h, refs& l, ref& res,
		tref& m, const order& o, std::unordered_map<refs, ref>& memo);
	/**
	 * @brief Canonicalise an and-many worklist: sort by am_cmp, drop T,
	 * dedupe, AND adjacent leaves together, and collapse the whole list
	 * to {F} when it contains F or a complementary pair.
	 */
	static void am_sort(refs& b);
	/**
	 * @brief am_sort @p v, then rewrite it using one @p memo hit: if some
	 * memoised argument set is a subset of @p v, replace that subset by its
	 * memoised result ({F} collapses the list). Returns true iff such a hit
	 * was applied; callers iterate until @p v stops changing.
	 */
	static bool am_simplify(refs& v, const std::unordered_map<refs, ref>& memo);
#ifdef TAU_CACHE
	/**
	 * @brief An entry of and_many_memo whose key is a subset of @p v
	 * (am_sort-ed), found through and_many_firsts, or null; reindexes the
	 * entries first when the memo changed other than through memo_and_many.
	 */
	static const cache_and_many_t::value_type* memo_subset(const refs& v);
#endif
	/** @brief memo[v] = r, the key indexed in and_many_firsts when @p memo
	 *  is and_many_memo; returns the stored value. */
	static ref memo_and_many(std::unordered_map<refs, ref>& memo, refs v,
		ref r);
	/**
	 * @brief True iff every element of @p small occurs in @p big; both
	 * must be non-empty and am_sort-ed (binary search plus range/size
	 * quick rejects rely on that).
	 */
	static bool subset(const refs& small, const refs& big);
	/** @brief Copy of @p x with the output-inverter flag cleared. */
	static ref abs(ref x);
	// Memoised recursive workers, independent of TAU_CACHE: the public
	// entry points thread through a static map when TAU_CACHE is on, or
	// a fresh local one otherwise.
	/// Worker of bdd_and(ref, ref, const order&).
	static ref bdd_and(ref x, ref y, const order& o,
		std::unordered_map<std::array<ref, 2>, ref>& memo);
	/// Worker of bdd_ite(ref, ref, ref, const order&).
	static ref bdd_ite(ref f, ref g, ref h, const order& o,
		std::unordered_map<std::array<ref, 3>, ref>& memo);
	/// The and inside an operation whose public entry has synced the
	/// memos with @p o: under TAU_CACHE it uses and_memo without comparing
	/// @p o with last_order again.
	static ref and_synced(ref x, ref y, const order& o);
	/// The or, as and_synced.
	static ref or_synced(ref x, ref y, const order& o);
	/// The ite, as and_synced (ite_memo).
	static ref ite_synced(ref f, ref g, ref h, const order& o);
	/// Worker of bdd_ex and bdd_quant: applies the quantifiers of @p v
	/// from index @p i on, in increasing rank; @p var_of gives the
	/// variable of an entry and @p is_ex whether it is existential.
	static ref bdd_quant_impl(ref x, const auto& v, size_t i, const order& o,
		auto& memo, auto var_of, auto is_ex);
	/// Worker of bdd_compose(ref, subs_t, const order&): @p subs sorted by
	/// rank, applied from index @p i on.
	static ref bdd_compose_impl(ref x, const subs_t& subs, size_t i,
		const order& o, std::unordered_map<ref, ref>& memo);
	// Memoised worker for to_tau_term(ref, size_t): shared BDD nodes are
	// rebuilt once per top-level call instead of once per path.
	static tref to_tau_term(ref x, size_t term_type,
		std::unordered_map<ref, tref>& memo);

};

/**
 * @brief Reference-counted handle wrapping a `tau_term_bdd` reference.
 *
 * Acts as the user-facing view of a BDD node.  Holds an `htref` (hash-consed
 * tree reference) to the underlying `tau_term_bdd` node plus an output
 * inverter flag.  A global universe map `U` links Tau tree refs to handles,
 * enabling GC of BDD nodes when the originating Tau term is collected.
 *
 * @tparam node Tree node type.
 */
template <NodeType node>
struct tau_term_bdd_handle {
	using order        = subtree_unordered_map<node, int_t>; ///< @brief Variable ordering map.
	using ref          = tau_bdd_ref<node>;                  ///< @brief BDD reference type.
	using refs         = std::vector<ref>;                   ///< @brief Vector of BDD references.
	using term_handle  = tau_term_bdd_handle;                ///< @brief Self alias.
	using term_handles = std::vector<term_handle>;           ///< @brief Vector of handles.
	using tbdd         = tau_term_bdd<node>;                 ///< @brief Underlying BDD type.
	using quants       = std::vector<std::pair<tref, typename tbdd::Quantifier>>; ///< @brief Quantifier list.
	using universe_t   = std::unordered_map<tref, term_handle>; ///< @brief Universe type.

	/** @brief Universe map: Tau tree ref → BDD handle (non-unique). */
	static universe_t& U;

	/** @brief Construct a handle directly from a BDD @p ref. */
	explicit tau_term_bdd_handle(ref x);
	/** @brief Construct from a Tau tree ref @p b and inversion flag. */
	tau_term_bdd_handle(tref b, const bool _inv) : h(tbdd::geth(b)), inv(_inv) {}
	/** @brief Construct from an existing `htref` and inversion flag. */
	tau_term_bdd_handle(htref _h, const bool _inv) : h(std::move(_h)), inv(_inv) {}

	/** @brief Build a BDD handle from Tau formula @p term using variable order @p o. */
	static term_handle build(tref term, const order& o);
	/** @brief Convert a handle back to a Tau tree node with type @p term_type.
	 * Each call mints a fresh BDD_ID node and registers the tau-node → handle
	 * mapping in @p U for later lookup; nothing is deduplicated (converting
	 * the same handle twice yields two distinct tau nodes). */
	static tref convert_to_tau_node(term_handle handle, size_t term_type);
	/** @brief Build a Tau node from @p term using @p o; registers the mapping
	 * in @p U (see the handle overload -- no deduplication). */
	static tref convert_to_tau_node(tref term, const order& o);
	/** @brief Retrieve the BDD handle for an existing Tau BDD node @p tau_node,
	 * or nullopt if @p tau_node has no entry in @p U (DBG-asserted not to
	 * happen). */
	static std::optional<term_handle> convert_to_handle(tref tau_node);
	/** @brief Convert this handle to a Tau term of type @p term_type. */
	tref to_tau_term(size_t term_type) const;

	/** @brief AND with @p other under @p o. */
	term_handle bdd_and(term_handle other, const order& o) const;
	/** @brief OR with @p other under @p o. */
	term_handle bdd_or(term_handle other, const order& o) const;
	/** @brief NOT (flips `inv`). */
	term_handle bdd_not() const;
	/** @brief AND of all @p bdds under @p o. */
	static term_handle bdd_and_many(const term_handles& bdds, const order& o);
	/** @brief OR of all @p bdds under @p o. */
	static term_handle bdd_or_many(const term_handles& bdds, const order& o);
	/** @brief Existentially quantify @p v from this handle under @p o. */
	term_handle bdd_ex(const trefs& v, const order& o) const;
	/** @brief Universally quantify @p v from this handle under @p o. */
	term_handle bdd_all(const trefs& v, const order& o) const;
	/** @brief Apply quantifier sequence @p q from this handle under @p o. */
	term_handle bdd_quant(const quants& q, const order& o) const;
	/** @brief If-then-else of this (condition), @p g (then), @p h (else) under @p o. */
	term_handle bdd_ite(term_handle g, term_handle h, const order& o) const;

	/** @brief Substitute variable @p xi with @p g under @p o. */
	term_handle bdd_compose(tref xi, term_handle g, const order& o) const;
	/** @brief Apply simultaneous substitutions @p subs under @p o. */
	term_handle bdd_compose(const std::vector<std::pair<tref, term_handle>>& subs, const order& o) const;

	/** @brief Substitute @p var with @p with in the BDD nodes of @p formula.
	 *
	 * Each `bf` node of @p formula registered in @p U is replaced by a new
	 * BDD node (convert_to_tau_node) of its BDD composed with @p with for
	 * @p var under @p o; the subtree of a replaced node is not visited. */
	static tref substitute(tref formula, tref var, term_handle with, const order& o);

	/** @brief Return the underlying BDD reference. */
	ref get() const;

	/** @brief Return the free Tau variables of every decision variable and
	 *  leaf of the BDD rooted at @p bdd_tref (empty for null); cached per
	 *  root, so the reference stays valid. */
	static const trefs& get_free_tau_vars(tref bdd_tref);

	/** @brief Free every BDD node no handle keeps alive (those under T and
	 *  F excepted) and release the anchors of the atoms no remaining node
	 *  names, so the next Tau tree sweep can collect them. The BDD store
	 *  is otherwise never swept, so without this it grows for the life of
	 *  the process. Also empties the memo tables and the free-variable
	 *  cache, which name nodes of the store.
	 *
	 *  Call it only when no `tau_term_bdd::ref` is held outside a handle
	 *  (e.g. from `api::reset`), and after a Tau tree sweep, which drops
	 *  the `U` rows (and so the handles) of unreachable BDD terms.
	 *  @return The number of nodes freed. */
	static size_t collect();

	/** @brief Equality comparison. */
	bool operator==(const tau_term_bdd_handle& other) const;
	/** @brief Inequality comparison. */
	bool operator!=(const tau_term_bdd_handle& other) const;

	htref h;       ///< @brief Underlying hash-consed BDD tree reference.
	bool inv = false; ///< @brief Output inverter flag.

private:
	/// BDD root -> interned free variables.
	using bdd_fv_cache_t = std::unordered_map<tref, free_vars_ref>;
	/// The process-wide cache of get_free_tau_vars.
	static bdd_fv_cache_t& fv_cache();
	/**
	 * @brief Worker for get_free_tau_vars: inserts into @p merged the
	 * free variables of every decision variable in the BDD rooted at
	 * @p bdd_tref, reusing (but not filling) per-node results already
	 * present in @p cache.
	 */
	static void get_free_tau_vars_impl(tref bdd_tref, subtree_set<node>& merged,
		bdd_fv_cache_t& cache);
};

/// Short name of tau_term_bdd_handle.
template<NodeType node>
using term_handle = tau_term_bdd_handle<node>;

} // namespace idni::tau_lang

/// @brief `std::hash` specialisation for `tau_bdd_node<T>`.
template<typename T>
struct std::hash<idni::tau_lang::tau_bdd_node<T>> {
	size_t operator()(auto& n) const;
};

/// @brief `std::hash` specialisation for `tau_bdd_ref<T>`.
template<typename T>
struct std::hash<idni::tau_lang::tau_bdd_ref<T>> {
	size_t operator()(auto& r) const;
};

/// @brief `std::hash` specialisation for a pair of `tau_bdd_ref<T>` (AND cache key).
template<typename T>
struct std::hash<std::array<idni::tau_lang::tau_bdd_ref<T>, 2>> {
	size_t operator()(auto& a) const;
};

/// @brief `std::hash` specialisation for a triple of `tau_bdd_ref<T>` (ITE cache key).
template<typename T>
struct std::hash<std::array<idni::tau_lang::tau_bdd_ref<T>, 3>> {
	size_t operator()(auto& a) const;
};

/// @brief `std::hash` specialisation for `term_handle<T>`.
template<typename T>
struct std::hash<idni::tau_lang::term_handle<T>> {
	size_t operator()(auto& th) const;
};

#include "tau_bdd.tmpl.h"

#endif //TAU_TAU_BDD_H
