// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef TAU_TAU_BDD_TMPL_H
#define TAU_TAU_BDD_TMPL_H

#include "tau_bdd.h"
#include "reset_hooks.h"
#include "global_limits.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "tau_bdd"

namespace idni::tau_lang {

// tau_bdd_node<node>::v (and tau_term_bdd<node>::T/F's underlying leaf) are
// plain trefs into tree<node>'s hash-cons pool, embedded in tau_term_bdd
// nodes that live in a *separate* hash-cons pool (bintree<tau_bdd_node<node>>).
// tree<node>::gc() has no visibility into that retention: if nothing else
// keeps the atom reachable (e.g. a test calling gc() with an empty keep set
// between test cases), the atom gets collected while tau_term_bdd nodes keep
// dereferencing it, reading freed/reused memory. Anchor every atom that
// becomes a BDD leaf/decision-variable via tau::geth() so tree<node>::gc()'s
// reachability scan (which treats any live htref as a root) keeps it around,
// mirroring how ba_types<node> anchors its registered type trees.
//
// The anchor lasts as long as a BDD node names the atom: the BDD store is
// swept at a reset (collect_with_tau), and a node that did not survive is
// never read again, not even by the next hash-cons lookup. The sweep's
// callback releases the anchors of the atoms no surviving node names, so
// the atoms of a dropped query do not stay interned across a reset.
template <NodeType node>
inline tref protect_bdd_atom(tref v) {
	using store = bintree<tau_bdd_node<node>>;
	// live: a node naming the atom survived the sweep in progress
	struct anchor { htref atom; bool live = false; };
	static std::unordered_map<tref, anchor> atoms;
	static const bool registered = [] {
		std::unique_lock lock(store::mutex());
		store::gc_callbacks.push_back(
			[](const std::unordered_set<tref>& kept) {
				// Runs with the BDD store's mutex held by its sweep:
				// kept holds the surviving BDD nodes only, which are
				// safe to read; the atoms are compared by address.
				for (tref b : kept)
					if (auto it = atoms.find(store::get(b).value.v);
						it != atoms.end()) it->second.live = true;
				for (auto it = atoms.begin(); it != atoms.end(); )
					if (it->second.live) it->second.live = false, ++it;
					else it = atoms.erase(it);
			});
		return true;
	}();
	(void)registered;
	if (atoms.contains(v)) return v;
	// the anchor first: a failed allocation leaves the atom unseen, and the
	// next call anchors it, never seen and not anchored
	htref atom = tree<node>::geth(v);
	atoms.emplace(v, anchor{ std::move(atom) });
	return v;
}

/** @internal @copydoc tau_bdd_node::operator==(const tau_bdd_node&) const @endinternal */
template <NodeType node>
bool tau_bdd_node<node>::operator==(const tau_bdd_node<node>& other) const {
	using tau = tree<node>;
	return this->inv_v == other.inv_v && this->inv_h == other.inv_h &&
		this->inv_l == other.inv_l && tau::subtree_equals(this->v, other.v);
}

/** @internal @copydoc tau_bdd_node::operator!=(const tau_bdd_node&) const @endinternal */
template<NodeType node>
bool tau_bdd_node<node>::operator!=(const tau_bdd_node& other) const {
	return !(*this == other);
}

/** @internal @copydoc tau_bdd_node::operator<(const tau_bdd_node&) const @endinternal */
template<NodeType node>
bool tau_bdd_node<node>::operator<(const tau_bdd_node& other) const {
	using tau = tree<node>;
	if (tau::get(this->v) != tau::get(other.v))
		return tau::subtree_less(this->v, other.v);
	if (this->inv_v != other.inv_v) return this->inv_v < other.inv_v;
	if (this->inv_h != other.inv_h) return this->inv_h < other.inv_h;
	if (this->inv_l != other.inv_l) return this->inv_l < other.inv_l;
	return false;
}

/** @internal @copydoc tau_bdd_ref::operator==(const tau_bdd_ref&) const @endinternal */
template<NodeType node>
bool tau_bdd_ref<node>::operator==(const tau_bdd_ref& other) const {
	using bdd = bintree<tau_bdd_node<node>>;
	const auto& b_this = bdd::get(this->b);
	const auto& b_other = bdd::get(other.b);
	return this->inv == other.inv && b_this.l == b_other.l &&
		b_this.r == b_other.r && b_this.value == b_other.value;
}

/** @internal @copydoc tau_bdd_ref::operator!=(const tau_bdd_ref&) const @endinternal */
template<NodeType node>
bool tau_bdd_ref<node>::operator!=(const tau_bdd_ref& other) const {
	return !(*this == other);
}

/** @internal @copydoc tau_bdd_ref::operator<(const tau_bdd_ref&) const @endinternal */
template<NodeType node>
bool tau_bdd_ref<node>::operator<(const tau_bdd_ref& other) const {
	using bdd = bintree<tau_bdd_node<node>>;
	if (bdd::get(this->b) == bdd::get(other.b)) return this->inv < other.inv;
	return bdd::get(this->b) < bdd::get(other.b);
}

// The leaf T and F share. Its handle keeps it through a sweep of the BDD
// store, which frees every node no handle reaches, and the handle on its
// atom keeps that through a sweep of the Tau tree; neither depends on the
// order the collectors are registered in.
template<NodeType node>
inline tref term_bdd_terminal() {
	using bdd = tau_term_bdd<node>;
	static const htref atom = tree<node>::geth(tree<node>::get(tree<node>::bf_t));
	static const htref terminal = bdd::geth(bdd::get(
		typename bdd::bdd_node(atom->get()), nullptr, nullptr));
	return terminal->get();
}

template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::T = tau_term_bdd::ref(
	term_bdd_terminal<node>(), false);

template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::F = tau_term_bdd::ref(
	term_bdd_terminal<node>(), true);

#ifdef TAU_CACHE
template<NodeType node>
tau_term_bdd<node>::cache_and_t tau_term_bdd<node>::and_memo;

template<NodeType node>
tau_term_bdd<node>::cache_ex_t tau_term_bdd<node>::ex_memo;

template<NodeType node>
tau_term_bdd<node>::cache_and_many_t tau_term_bdd<node>::and_many_memo;

template<NodeType node>
tau_term_bdd<node>::and_many_firsts_t tau_term_bdd<node>::and_many_firsts;

template<NodeType node>
size_t tau_term_bdd<node>::and_many_indexed = 0;

template<NodeType node>
tau_term_bdd<node>::cache_quant_t tau_term_bdd<node>::quant_memo;

template<NodeType node>
tau_term_bdd<node>::cache_ite_t tau_term_bdd<node>::ite_memo;

template<NodeType node>
tau_term_bdd<node>::order tau_term_bdd<node>::last_order;

template<NodeType node>
bool tau_term_bdd<node>::has_last_order = false;

/** @internal @copydoc tau_term_bdd::clear_caches() @endinternal */
template<NodeType node>
void tau_term_bdd<node>::clear_caches() {
	and_memo.clear();
	ex_memo.clear();
	and_many_memo.clear();
	and_many_firsts.clear();
	and_many_indexed = 0;
	quant_memo.clear();
	ite_memo.clear();
	// The memo tables are only valid under the order they were computed
	// with, so a genuine order change must invalidate all five together
	// -- there is no way to partially reuse a memo entry computed under
	// a different variable order. This is unrelated to gc: a Tau-tree
	// sweep no longer clears these tables (see interpreter::maybe_gc);
	// instead collect_live_refs() pins last_order's keys and
	// prune_caches() (registered as a gc_callback) drops only the
	// ex_memo/quant_memo entries that actually reference a swept tref.
	last_order.clear();
	has_last_order = false;
}

/** @internal @copydoc tau_term_bdd::prune_caches(const std::unordered_set<tref>&) @endinternal */
template<NodeType node>
void tau_term_bdd<node>::prune_caches(const std::unordered_set<tref>& kept) {
	// and_memo, and_many_memo and ite_memo hold no Tau trefs -- their
	// keys and values are BDD-store refs, never a raw tau tref -- so a
	// Tau-tree sweep cannot invalidate them; leave them untouched.
	for (auto it = ex_memo.begin(); it != ex_memo.end(); ) {
		bool live = true;
		for (tref t : it->first) if (!kept.contains(t)) { live = false; break; }
		// Iterator-based erase only: erasing by key would invoke
		// std::map's pointer-comparing std::less on a tref that may
		// already be dangling.
		if (!live) it = ex_memo.erase(it);
		else ++it;
	}
	for (auto it = quant_memo.begin(); it != quant_memo.end(); ) {
		bool live = true;
		for (const auto& [t, _] : it->first) if (!kept.contains(t)) { live = false; break; }
		if (!live) it = quant_memo.erase(it);
		else ++it;
	}
}

/** @internal @copydoc tau_term_bdd::sync_order_cache(const order&) @endinternal */
template<NodeType node>
void tau_term_bdd<node>::sync_order_cache(const order& o) {
	// Lazily register prune_caches() as a bintree<node>::gc_callback,
	// exactly once. sync_order_cache() is the single choke point every
	// public entry point (bdd_and, bdd_and_many, bdd_ite, bdd_ex,
	// bdd_quant) calls before
	// touching a memo table, so this is guaranteed to run before any
	// ex_memo/quant_memo entry exists; the function-local static's
	// initialisation is thread-safe. An inline static data member of
	// this class template would only be instantiated on odr-use, which
	// is not reliable here. bintree<node>::mutex() (the Tau tree's own
	// mutex, not the BDD store's) is taken the same way create_cache()
	// takes it, protecting gc_callbacks; sync_order_cache() is never
	// called from inside bintree<node>::gc(), so this cannot deadlock
	// against the exclusive lock gc() holds while running gc_callbacks.
	static const bool registered = [] {
		{
			std::unique_lock lock(bintree<node>::mutex());
			bintree<node>::gc_callbacks.push_back(
				[](const std::unordered_set<tref>& kept) {
					// Runs with bintree<node>::mutex() held exclusively by
					// the sweeping gc() -- touch nothing but pointer-set
					// lookups and iterator-based erases on our own maps.
					// No bintree::get/tau::get/comparator/hasher call is
					// safe here: those dereference nodes that may already
					// be freed, and would also deadlock re-locking it.
					tau_term_bdd<node>::prune_caches(kept);
				});
		}
		{
			// A sweep of the BDD store (collect_with_tau) frees the
			// nodes the memo tables may name, and their hashes read
			// the node: drop all five together, without hashing a key,
			// before a freed slot is reused. One store's lock at a time.
			std::unique_lock lock(tau_term_bdd::mutex());
			tau_term_bdd::gc_callbacks.push_back(
				[](const std::unordered_set<tref>&) {
					tau_term_bdd<node>::clear_caches();
				});
		}
		on_reset([] { tau_term_bdd<node>::clear_caches(); });
		return true;
	}();
	(void)registered;

	if (has_last_order && o == last_order) return;
	clear_caches();
	last_order = o;
	has_last_order = true;
}
#endif

/** @internal @copydoc tau_term_bdd::make_canonical(ref&, ref&) @endinternal */
template<NodeType node>
void tau_term_bdd<node>::make_canonical(ref& x, ref& y) {
	if (y < x) std::swap(x,y);
}

/** @internal @copydoc tau_term_bdd::less_then(tref, tref, const order&) @endinternal */
template<NodeType node>
bool tau_term_bdd<node>::less_then(tref x, tref y, const order& o) {
	const auto xiter = o.find(x), yiter = o.find(y);
	// Both variables must be present in the order for comparison
	if (xiter == o.end() || yiter == o.end()) return false;
	return xiter->second < yiter->second;
}

/** @internal @copydoc tau_term_bdd::add(tref, ref, ref) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::add(tref v, ref h, ref l) {
	DBG(assert(v != nullptr && h.b != nullptr && l.b != nullptr));
	using tau = tree<node>;
	// Every decision node asked for is a poll of the limits of the command
	// (global_limits.h): a computation over decision variables alone builds
	// no tree<node> node, which would poll, and a bad variable order makes
	// the BDD exponential, so without this a limit never stops it. The poll
	// comes before any table changes, so a limit leaves the store as it was.
	poll_limits();
	if (h == l) return h;
	protect_bdd_atom<node>(v);
	bool inv_v = false;
	// Input inverter (inv_v, the children stored swapped): the variable of
	// the stored high child is not less, in subtree_less, than that of the
	// stored low one
	if (tau::subtree_less(tau_term_bdd::get(h.b).value.v, tau_term_bdd::get(l.b).value.v)) {
		std::swap(h,l);
		inv_v = true;
	}
	ref r;
	// Output inverter (r.inv): the edge to the stored low child is not
	// inverted
	if (l.inv) {
		h.inv = !h.inv;
		l.inv = !l.inv;
		r.inv = true;
	}
	r.b = tau_term_bdd::get(bdd_node(v, inv_v, h.inv, l.inv), h.b, l.b);
	return r;
}

/** @internal @copydoc tau_term_bdd::add(tref) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::add(tref leaf) {
	using tau = tree<node>;
	poll_limits();
	// We remove the right sibling of leaf as a precaution
	// In principle, this makes comparisons between leaf not require
	// tau::subtree_equals
	leaf = tau::trim_right_sibling(leaf);
	const tau& tl = tau::get(leaf);
	if (tl.is(tau::bf_t)) return T;
	if (tl.is(tau::bf_f)) return F;
	// In case leaf is negated, use inverter
	if (tl.is(tau::bf_neg)) {
		tref v = tau::trim2(leaf);
		protect_bdd_atom<node>(v);
		const auto bn = bdd_node(v);
		return ref(tau_term_bdd::get(bn, nullptr, nullptr), true);
	} else {
		protect_bdd_atom<node>(leaf);
		const auto bn = bdd_node(leaf);
		return ref(tau_term_bdd::get(bn, nullptr, nullptr), false);
	}
}

/** @internal @copydoc tau_term_bdd::get_var(ref) @endinternal */
template<NodeType node>
tref tau_term_bdd<node>::get_var(ref x) {
	using tau = tree<node>;
	tref v = tau_term_bdd::get(x.b).value.v;
	// If x is a leaf we need to consider inverter
	if (leaf(x)) {
		if (x.inv) v = tau::get(tau::bf_neg, tau::get(tau::bf, v));
	}
	DBG(assert(!tau::get(v).is(tau::bf)));
	return v;
}

/** @internal @copydoc tau_term_bdd::child(ref, bool) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::child(ref x, bool high) {
	const auto& y = tau_term_bdd::get(x.b);
	const bdd_node& yv = y.value;
	// The output inverter (x.inv) passes on to the child. The input
	// inverter (inv_v) stores the children swapped: the high child is then
	// r, the low l.
	const bool right = yv.inv_v == high;
	x.b = right ? y.r : y.l;
	if (right ? yv.inv_l : yv.inv_h) x.inv = !x.inv;
	return x;
}

/** @internal @copydoc tau_term_bdd::leaf(ref) @endinternal */
template<NodeType node>
bool tau_term_bdd<node>::leaf(ref l) {
	if (l == T || l == F) return true;
	const auto& tl = tau_term_bdd::get(l.b);
	return tl.l == nullptr && tl.r == nullptr;
}

/** @internal @copydoc tau_term_bdd::build_bdd(tref, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::build_bdd(tref f, const order& o) {
	std::unordered_map<tref, ref> memo;
	return build_bdd(f, o, memo);
}

template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::build_bdd(tref f, const order& o,
	std::unordered_map<tref, ref>& memo) {
	if (auto it = memo.find(f); it != memo.end())
		return it->second;
	ref r = build_bdd_step(f, o, memo);
	memo.emplace(f, r);
	return r;
}

template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::build_bdd_step(tref f, const order& o,
	std::unordered_map<tref, ref>& memo) {
	using tau = tree<node>;
	DBG(assert(tau::get(f).get_type() != tau::wff));
	// If the current tree is considered to be a BDD variable, it is
	// contained in o
	if (auto it = o.find(f); it != o.end()) {
		// Current tree is variable
		return from_bit(f);
	}
	switch (auto nt = tau::get(f).get_type()) {
		case tau::bf: return build_bdd(tau::trim(f), o, memo);
		case tau::bf_and: {
			refs bdds;
			for (tref c : get_cnf_bf_clauses<node>(f))
				bdds.emplace_back(build_bdd(c, o, memo));
			return bdd_and_many(std::move(bdds), o);
		}
		case tau::bf_or: {
			refs bdds;
			for (tref d : get_dnf_bf_clauses<node>(f))
				bdds.emplace_back(build_bdd(d, o, memo));
			return bdd_or_many(std::move(bdds), o);
		}
		case tau::bf_xor: {
			const tau& tf = tau::get(f);
			const ref a = build_bdd(tf.first(), o, memo);
			const ref b = build_bdd(tf.second(), o, memo);
			return bdd_or(
				bdd_and(a, bdd_not(b), o),
				bdd_and(bdd_not(a), b, o), o);
		}
		case tau::bf_neg: {
			const tau& tf = tau::get(f);
			return bdd_not(build_bdd(tf.first(), o, memo));
		}
		case tau::BDD_ID: {
			// Get the BDD corresponding to the ID.
			// Invariant: U's keys are TYPED bf nodes; this
			// plain get(bf, ...) key only matches because the
			// construction hook propagates the child's ba_type up.
			// If build_bdd ever runs inside a hooks-off scope
			// (use_hooks_guard(false)), this lookup misses and the
			// DBG-assert below fires (Release would fall back to
			// treating the BDD as one opaque atom).
			const auto& m = term_handle<node>::U;
			auto it = m.find(tau::get(tau::bf, tau::trim_right_sibling(f)));
			if (it != m.end()) {
				return it->second.get();
			} else {
				// If the BDD id is not found,
				// something went wrong
				DBG(assert(false));
				return add(f);
			}
		}
		default: {
			return add(f);
		}
	}
}

/** @internal @copydoc tau_term_bdd::from_bit(tref) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::from_bit(tref v) {
	return add(v, T, F);
}

/** @internal @copydoc tau_term_bdd::bdd_and(ref, tref) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_and(ref x, tref y) {
	using tau = tree<node>;
	if (x == T) return add(y);
	if (x == F) return F;
#ifdef TAU_CACHE
	// Canonicalize like the (ref, ref) variant, so entries from
	// either variant hit the same memo slot.
	ref yr = add(y);
	{ ref xc = x, yc = yr; make_canonical(xc, yc);
	  if (auto it = and_memo.find({xc, yc}); it != and_memo.end())
		return it->second; }
#endif
	tref v = get_var(x);
	if (leaf(x)) return add(tau::trim(tau::build_bf_and(
		tau::get(tau::bf, v), tau::get(tau::bf, y))));
	ref r = add(v, bdd_and(get_high(x), y), bdd_and(get_low(x), y));
#ifdef TAU_CACHE
	{ ref xc = x, yc = yr; make_canonical(xc, yc);
	  and_memo.emplace(std::array<ref, 2>{xc, yc}, r); }
#endif
	return r;
}

/** @internal @copydoc tau_term_bdd::bdd_and(ref, ref, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_and(ref x, ref y, const order& o) {
	// Fresh per-call memo when there is no persistent (TAU_CACHE) one to
	// thread instead -- see the memoised worker below: the recursion is
	// always memoized within this call, so shared sub-BDDs reached via
	// different paths are computed once, not once per path.
#ifdef TAU_CACHE
	sync_order_cache(o);
	return bdd_and(x, y, o, and_memo);
#else
	std::unordered_map<std::array<ref, 2>, ref> local_memo;
	return bdd_and(x, y, o, local_memo);
#endif
}

/** @internal @copydoc tau_term_bdd::bdd_and(ref, ref, const order&, std::unordered_map<std::array<ref,2>,ref>&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_and(ref x, ref y, const order& o,
	std::unordered_map<std::array<ref, 2>, ref>& memo) {
	// Check trivial cases
	if (x == F || y == F || x == bdd_not(y)) return F;
	if (x == T || x == y) return y;
	if (y == T) return x;
	make_canonical(x, y);
	if (auto it = memo.find(std::array<ref, 2>{x, y}); it != memo.end())
		return it->second;
	// Check if x and y is a leaf
	if (leaf(x)) return bdd_and(y, get_var(x));
	if (leaf(y)) return bdd_and(x, get_var(y));
	// Compare v of x and y for further traversal
	tref xv = get_var(x);
	tref yv = get_var(y);
	ref r;
	if (tree<node>::subtree_equals(xv, yv)) {
		r = add(xv, bdd_and(get_high(x), get_high(y), o, memo),
			bdd_and(get_low(x), get_low(y), o, memo));
	} else if (less_then(xv, yv, o)) {
		// var of x is smaller than var of y
		r = add(xv, bdd_and(get_high(x), y, o, memo),
			bdd_and(get_low(x), y, o, memo));
	} else {
		r = add(yv, bdd_and(get_high(y), x, o, memo),
			bdd_and(get_low(y), x, o, memo));
	}
	memo.emplace(std::array<ref, 2>{x, y}, r);
	return r;
}

/** @internal @copydoc tau_term_bdd::and_synced(ref, ref, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::and_synced(ref x, ref y,
	const order& o)
{
#ifdef TAU_CACHE
	return bdd_and(x, y, o, and_memo);
#else
	return bdd_and(x, y, o);
#endif
}

/** @internal @copydoc tau_term_bdd::or_synced(ref, ref, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::or_synced(ref x, ref y,
	const order& o)
{
	return bdd_not(and_synced(bdd_not(x), bdd_not(y), o));
}

/** @internal @copydoc tau_term_bdd::ite_synced(ref, ref, ref, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::ite_synced(ref f, ref g, ref h,
	const order& o)
{
#ifdef TAU_CACHE
	return bdd_ite(f, g, h, o, ite_memo);
#else
	return bdd_ite(f, g, h, o);
#endif
}

/** @internal @copydoc tau_term_bdd::bdd_or(ref, ref, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_or(ref x, ref y, const order& o) {
	return bdd_not(bdd_and(bdd_not(x), bdd_not(y), o));
}

/** @internal @copydoc tau_term_bdd::bdd_not(ref) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_not(ref x) {
	return x.inv = !x.inv, x;
}

/** @internal @copydoc tau_term_bdd::bdd_ite(ref, ref, ref, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_ite(ref f, ref g, ref h,
	const order& o) {
	// See bdd_and's public entry: always memoize the recursion within
	// this call, via the static ite_memo (TAU_CACHE, cross-call too) or a
	// fresh local map otherwise.
#ifdef TAU_CACHE
	sync_order_cache(o);
	return bdd_ite(f, g, h, o, ite_memo);
#else
	std::unordered_map<std::array<ref, 3>, ref> local_memo;
	return bdd_ite(f, g, h, o, local_memo);
#endif
}

/** @internal @copydoc tau_term_bdd::bdd_ite(ref, ref, ref, const order&, std::unordered_map<std::array<ref,3>,ref>&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_ite(ref f, ref g, ref h,
	const order& o, std::unordered_map<std::array<ref, 3>, ref>& memo) {
	using tau = tree<node>;
	// Rule 1: normalize complement on f
	if (f.inv) { f.inv = false; std::swap(g, h); }
	// Terminal reductions (f.inv == false guaranteed)
	if (f == T) return g;
	if (f == F) return h;
	if (g == h) return g;
	if (g == T && h == F) return f;
	if (g == F && h == T) return bdd_not(f);
	if (g == T) return or_synced(f, h, o);
	if (h == F) return and_synced(f, g, o);
	if (g == F) return and_synced(bdd_not(f), h, o);
	if (h == T) return or_synced(bdd_not(f), g, o);
	if (g == f) return or_synced(f, h, o);
	if (h == f) return and_synced(f, g, o);
	if (g == bdd_not(f)) return and_synced(bdd_not(f), h, o);
	if (h == bdd_not(f)) return or_synced(bdd_not(f), g, o);
	// A leaf condition (a constant of the algebra, or an atom out of the
	// order) has no variable to split on: compose it. The top variable
	// below is then the one of a decision node.
	if (leaf(f))
		return or_synced(and_synced(f, g, o),
			and_synced(bdd_not(f), h, o), o);
	// Rule 2: normalize common complement on g and h
	bool out_inv = false;
	if (g.inv && h.inv) { g.inv = false; h.inv = false; out_inv = true; }
	const std::array<ref, 3> key = {f, g, h};
	if (auto it = memo.find(key); it != memo.end())
		return out_inv ? bdd_not(it->second) : it->second;
	// Top variable: minimum rank among the three BDD roots
	tref top = get_var(f);
	auto upd = [&](ref x) {
		if (!leaf(x)) { tref v = get_var(x); if (less_then(v, top, o)) top = v; }
	};
	upd(g); upd(h);
	// Co-factor inline — no temporary BDD allocation
	auto cof = [&](ref x, bool hi) -> ref {
		if (leaf(x) || !tau::subtree_equals(get_var(x), top)) return x;
		return child(x, hi);
	};
	ref r = add(top,
		bdd_ite(cof(f, true),  cof(g, true),  cof(h, true),  o, memo),
		bdd_ite(cof(f, false), cof(g, false), cof(h, false), o, memo));
	memo.emplace(key, r);
	return out_inv ? bdd_not(r) : r;
}

/** @internal @copydoc tau_term_bdd::bdd_compose(ref, tref, ref, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_compose(ref x, tref xi, ref g,
	const order& o) {
	return bdd_compose(x, subs_t{ { xi, g } }, o);
}

/** @internal @copydoc tau_term_bdd::bdd_compose(ref, subs_t, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_compose(ref x, subs_t subs,
	const order& o) {
	auto cmp = [&o](const auto& a, const auto& b) {
		return less_then(a.first, b.first, o); };
	sortc(subs, cmp);
#ifdef TAU_CACHE
	// the ites of bdd_compose_impl use ite_memo under this order
	sync_order_cache(o);
#endif
	std::unordered_map<ref, ref> memo;
	return bdd_compose_impl(x, subs, 0, o, memo);
}

/** @internal @copydoc tau_term_bdd::bdd_compose_impl(ref, const subs_t&, size_t, const order&, std::unordered_map<ref, ref>&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_compose_impl(ref x,
	const subs_t& subs, size_t i, const order& o,
	std::unordered_map<ref, ref>& memo) {
	using tau = tree<node>;
	if (leaf(x) || i >= subs.size()) return x;
	if (auto it = memo.find(x); it != memo.end()) return it->second;
	tref var = get_var(x);
	while (i < subs.size() && less_then(subs[i].first, var, o)) ++i;
	if (i >= subs.size()) return x;
	ref r;
	if (tau::subtree_equals(subs[i].first, var))
		r = ite_synced(subs[i].second,
			bdd_compose_impl(get_high(x), subs, i + 1, o, memo),
			bdd_compose_impl(get_low(x), subs, i + 1, o, memo), o);
	else
		r = ite_synced(from_bit(var),
			bdd_compose_impl(get_high(x), subs, i, o, memo),
			bdd_compose_impl(get_low(x), subs, i, o, memo), o);
	return memo.emplace(x, r).first->second;
}

/** @internal @copydoc tau_term_bdd::bdd_ex(ref, trefs, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_ex(ref x, trefs v,
	const order& o) {
	// sort v, so the smallest variable is up front
	auto cmp = [&o](tref e1, tref e2){return less_then(e1,e2, o);};
	sortc(v, cmp);
	// Always memoize the recursion within this call (fresh local map), on
	// top of which TAU_CACHE's static ex_memo, keyed by v, is the
	// optional cross-call persistence layer -- see bdd_and's public entry
	// for the same pattern.
	auto ex_var = [](tref e) { return e; };
	auto ex_only = [](tref) { return true; };
#ifdef TAU_CACHE
	sync_order_cache(o);
	return bdd_quant_impl(x, v, 0, o, ex_memo[v], ex_var, ex_only);
#else
	std::unordered_map<ref, ref> local_memo;
	return bdd_quant_impl(x, v, 0, o, local_memo, ex_var, ex_only);
#endif
}

/** @internal @copydoc tau_term_bdd::bdd_all(ref, trefs, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_all(ref x, trefs v,
	const order& o) {
	// We utilize existential quantification in order to share cache
	return bdd_not(bdd_ex(bdd_not(x), v, o));
}

/** @internal @copydoc tau_term_bdd::bdd_quant(ref, const quants&, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_quant(ref x, const quants& v,
	const order& o) {
	// v holds the logical quantification pattern, ie. we have the
	// assumption that the last entry is resolved first.
	// To ease the algorithm, we reverse the pattern
	quants v_rev (v.rbegin(), v.rend());
	// The single top-down pass needs the prefix in rank order. Out of order,
	// the variables are quantified one at a time, innermost first, which is
	// right in any order.
	for (size_t i = 1; i < v_rev.size(); ++i) {
		if (less_then(v_rev[i-1].first, v_rev[i].first, o)) continue;
		ref r = x;
		for (const auto& [var, q] : v_rev)
			r = q == Quantifier::ex ? bdd_ex(r, trefs{ var }, o)
				: bdd_all(r, trefs{ var }, o);
		return r;
	}
	auto quant_var = [](const auto& q) { return q.first; };
	auto quant_is_ex = [](const auto& q) { return q.second == Quantifier::ex; };
#ifdef TAU_CACHE
	sync_order_cache(o);
	return bdd_quant_impl(x, v_rev, 0, o, quant_memo[v], quant_var,
		quant_is_ex);
#else
	std::unordered_map<ref, ref> local_memo;
	return bdd_quant_impl(x, v_rev, 0, o, local_memo, quant_var,
		quant_is_ex);
#endif
}

// Memoised worker, used unconditionally (not just under TAU_CACHE): the
// callers (the public bdd_ex and bdd_quant above) always supply a memo,
// either a fresh local one or the persistent static ex_memo / quant_memo.
/** @internal @copydoc tau_term_bdd::bdd_quant_impl(ref, const auto&, size_t, const order&, auto&, auto, auto) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_quant_impl(ref x, const auto& v,
	size_t i, const order& o, auto& memo, auto var_of, auto is_ex) {
	using tau = tree<node>;
	const tref var = get_var(x);
	// If we have passed the last variable in v, we are done
	if (leaf(x) || i >= v.size() || less_then(var_of(v.back()), var, o))
		return x;
	if (auto it = memo.find(x); it != memo.end()) return it->second;
	// while current variable is bigger, increase index
	while (i < v.size() && less_then(var_of(v[i]), var, o)) ++i;
	if (i >= v.size()) return x;
	if (tau::subtree_equals(var_of(v[i]), var)) {
		// Eliminate the quantifier
		const ref h = get_high(x), l = get_low(x);
		const bool ex = is_ex(v[i]);
		return bdd_quant_impl(ex ? or_synced(h, l, o) : and_synced(h, l, o),
			v, ++i, o, memo, var_of, is_ex);
	}
	return memo.emplace(x, add(var,
		bdd_quant_impl(get_high(x), v, i, o, memo, var_of, is_ex),
		bdd_quant_impl(get_low(x), v, i, o, memo, var_of, is_ex))).first->second;
}

/** @internal @copydoc tau_term_bdd::to_tau_term(ref, size_t) @endinternal */
template<NodeType node>
tref tau_term_bdd<node>::to_tau_term(ref x, size_t term_type) {
	std::unordered_map<ref, tref> memo;
	return to_tau_term(x, term_type, memo);
}

// Memoised worker: term_type is constant within one top-level call, and
// shared BDD nodes recur across paths, so a memo keyed by the BDD ref
// avoids rebuilding the same subterm once per path.
template<NodeType node>
tref tau_term_bdd<node>::to_tau_term(ref x, size_t term_type,
	std::unordered_map<ref, tref>& memo) {
	using tau = tree<node>;

	if (x == T) return tau::_1(term_type);
	if (x == F) return tau::_0(term_type);

	if (const auto it = memo.find(x); it != memo.end()) return it->second;

	tref v = tau::get(tau::bf, get_var(x));
	ref h = get_high(x);
	ref l = get_low(x);

	if (leaf(x)) return memo.emplace(x, v), v;

	tref left = tau::build_bf_and(v, to_tau_term(h, term_type, memo));
	tref right = tau::build_bf_and(tau::build_bf_neg(v),
		to_tau_term(l, term_type, memo));
	tref res = tau::build_bf_or(left, right);
	return memo.emplace(x, res), res;
}

/** @internal @copydoc tau_term_bdd::bdd_and_many_iter(const refs&, refs&, refs&, ref&, tref&, const order&, std::unordered_map<refs,ref>&) @endinternal */
template<NodeType node>
size_t tau_term_bdd<node>::bdd_and_many_iter(const refs& v,
	refs& h, refs& l, ref& res, tref& m, const order& o,
	std::unordered_map<refs, ref>& memo) {
	using tau = tree<node>;
	size_t i;
	bool flag = false;
	// Choose first BDD that is not a leaf and assign variable to m
	for (i = 0; i != v.size(); ++i)
		if (!leaf(v[i])) {
			m = get_var(v[i]); break;
		} else if (v[i] == F) return res = F, 1;
	if (i == v.size()) {
		// All refs are leaves
		res = T;
		for (const ref& el : v) res = bdd_and(res, get_var(el));
		return 1;
	}
	// m becomes smallest variable
	for (; i != v.size(); ++i)
		if (!leaf(v[i])) {
			if ( less_then(get_var(v[i]), m, o) ) m = get_var(v[i]);
		} else if (v[i] == F) return res = F, 1;

	h.reserve(v.size()), l.reserve(v.size());
	for (i = 0; i != v.size(); ++i)
		// m holds the smallest variable, so unequal variables are bigger or leaves
		if (!tau::subtree_equals(get_var(v[i]), m)) h.push_back(v[i]);
		else if (get_high(v[i]) == F) { flag = true; break; }
		else if (get_high(v[i]) != T) h.push_back(get_high(v[i]));

	if (!flag) am_sort(h);
	for (i = 0; i != v.size(); ++i)
		// m holds the smallest variable, so unequal variables are bigger or leaves
		if (!tau::subtree_equals(get_var(v[i]), m)) l.push_back(v[i]);
		else if (get_low(v[i]) == F) {
			if (!flag) return 2;
			res = F;
			return 1;
		}
		else if (get_low(v[i]) != T) l.push_back(get_low(v[i]));

	am_sort(l);
	if (!flag) { if (h.size() && h[0] == F) flag = true; }
	if (l.size() && l[0] == F) return flag ? 3 : 2;
	if (flag) return 3;

	refs x;
	set_intersection(h.begin(),h.end(),l.begin(),l.end(),back_inserter(x),
			am_cmp);
	am_sort(x);
	if (x.size() > 1) {
		// n is a bounded container index.
		for (size_t n = 0; n < h.size();)
			if (hasbc(x, h[n], am_cmp))
				erase_at(h, n);
			else ++n;
		for (size_t n = 0; n < l.size();)
			if (hasbc(x, l[n], am_cmp))
				erase_at(l, n);
			else ++n;
		h.shrink_to_fit(), l.shrink_to_fit(), x.shrink_to_fit();
		ref r = bdd_and_many(std::move(x), o, memo);
		if (r == F) return res = F, 1;
		if (r != T) {
			if (!hasbc(h, r, am_cmp)) h.push_back(r), am_sort(h);
			if (!hasbc(l, r, am_cmp)) l.push_back(r), am_sort(l);
		}
	}
	return 0;
}

/** @internal @copydoc tau_term_bdd::bdd_and_many(refs, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_and_many(refs v, const order& o) {
	// See bdd_and's public entry: always memoize the recursion within
	// this call, via the static and_many_memo (TAU_CACHE, cross-call too)
	// or a fresh local map otherwise.
#ifdef TAU_CACHE
	sync_order_cache(o);
	return bdd_and_many(std::move(v), o, and_many_memo);
#else
	std::unordered_map<refs, ref> local_memo;
	return bdd_and_many(std::move(v), o, local_memo);
#endif
}

/** @internal @copydoc tau_term_bdd::bdd_and_many(refs, const order&, std::unordered_map<refs,ref>&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_and_many(refs v, const order& o,
	std::unordered_map<refs, ref>& memo) {
#ifdef TAU_CACHE
	// Cross-call pairwise-duplicate elimination: only meaningful against
	// the persistent and_memo (a local per-call memo never sees a prior
	// call's pairs to begin with), so stays TAU_CACHE-only.
	for (size_t n = 0; n < v.size(); ++n)
		for (size_t k = 0; k < n; ++k) {
			ref x, y;
			// Make assignment to x and y canonical
			if (v[n] < v[k]) x = v[n], y = v[k];
			else x = v[k], y = v[n];
			if (auto jt = and_memo.find({x, y}); jt != and_memo.end()) {
				// k and n are bounded container indices.
				erase_at(v, k);
				erase_at(v, n - 1);
				v.push_back(jt->second);
				n = n - 2;
				break;
			}
		}
#endif

	if (v.empty()) return T;
	if (v.size() == 1) return v[0];

#ifdef TAU_CACHE
	// Local, not function-static, so the recursion stays reentrant.
	refs v1;
	do {
		if (v1=v, am_simplify(v, memo), v.size()==1) return v[0];
	} while (v1 != v);
#endif

	if (v.empty()) return T;
	if (v.size() == 1) return v[0];

	if (auto it = memo.find(v); it != memo.end()) return it->second;

	if (v.size() == 2) {
		const ref r = and_synced(v[0], v[1], o);
		return memo_and_many(memo, std::move(v), r);
	}

	ref res = F, h, l;
	tref m = nullptr;
	refs vh, vl;
	switch (bdd_and_many_iter(v, vh, vl, res, m, o, memo)) {
		case 0: l = bdd_and_many(std::move(vl), o, memo),
			h = bdd_and_many(std::move(vh), o, memo);
			break;
		case 1: return memo_and_many(memo, std::move(v), res);
		case 2: h = bdd_and_many(std::move(vh), o, memo), l = F; break;
		case 3: h = F, l = bdd_and_many(std::move(vl), o, memo); break;
		default: { DBG(assert(false)); return ref(); }
	}
	const ref r = add(m, h, l);
	return memo_and_many(memo, std::move(v), r);
}

/** @internal @copydoc tau_term_bdd::memo_and_many(std::unordered_map<refs, ref>&, refs, ref) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::memo_and_many(
	std::unordered_map<refs, ref>& memo, refs v, ref r)
{
	auto [it, inserted] = memo.emplace(std::move(v), r);
#ifdef TAU_CACHE
	if (inserted && &memo == &and_many_memo && !it->first.empty()) {
		// an entry of the map stays where it is until the map is cleared
		and_many_firsts[it->first.front()].push_back(&*it);
		++and_many_indexed;
	}
#endif
	return it->second;
}

/** @internal @copydoc tau_term_bdd::bdd_or_many(refs, const order&) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::bdd_or_many(refs v, const order& o) {
	for (ref& el : v) el = bdd_not(el);
	return bdd_not(bdd_and_many(v, o));
}

/** @internal @copydoc tau_term_bdd::am_sort(refs&) @endinternal */
template<NodeType node>
void tau_term_bdd<node>::am_sort(refs& b) {
	sortc(b, am_cmp);
	// n is a bounded container index.
	for (size_t n = 0; n < b.size();)
		if (b[n] == T)
			erase_at(b, n);
		else if (b[n] == F) { b = {F}; return; }
		else if (!n) { ++n; continue; }
		else if (b[n] == b[n-1])
			erase_at(b, n);
		else if (b[n] == bdd_not(b[n-1])) { b = {F}; return; }
		else if (leaf(b[n]) && leaf(b[n-1])) {
			b[n-1] = bdd_and(b[n-1], get_var(b[n]));
			erase_at(b, n);
		}
		else ++n;
}

/** @internal @copydoc tau_term_bdd::am_simplify(refs&, const std::unordered_map<refs, ref>&) @endinternal */
template<NodeType node>
bool tau_term_bdd<node>::am_simplify(refs& v,
	const std::unordered_map<refs, ref>& memo) {
	am_sort(v);
	using entry = typename std::unordered_map<refs, ref>::value_type;
	auto scan = [&]() -> const entry* {
		for (const auto& x : memo) if (subset(x.first, v)) return &x;
		return nullptr;
	};
#ifdef TAU_CACHE
	const entry* hit = &memo == &and_many_memo ? memo_subset(v) : scan();
#else
	const entry* hit = scan();
#endif
	if (!hit) return false;
	const auto& [key, value] = *hit;
	if (value == F) return v={F}, true;
	// n is a bounded container index.
	for (size_t n = 0; n < v.size();)
		if (!hasbc(key, v[n], am_cmp)) ++n;
		else erase_at(v, n);
	if (!hasbc(v, value, am_cmp)) v.push_back(value);
	return true;
}

#ifdef TAU_CACHE
/** @internal @copydoc tau_term_bdd::memo_subset(const refs&) @endinternal */
template<NodeType node>
auto tau_term_bdd<node>::memo_subset(const refs& v)
	-> const cache_and_many_t::value_type*
{
	if (and_many_indexed != and_many_memo.size()) {
		and_many_firsts.clear();
		for (const auto& e : and_many_memo)
			if (!e.first.empty()) and_many_firsts[e.first.front()].push_back(&e);
		and_many_indexed = and_many_memo.size();
	}
	// a key that is a subset of v starts with an element of v
	for (const ref& e : v)
		if (auto it = and_many_firsts.find(e); it != and_many_firsts.end())
			for (const auto* entry : it->second)
				if (subset(entry->first, v)) return entry;
	return nullptr;
}
#endif

/** @internal @copydoc tau_term_bdd::subset(const refs&, const refs&) @endinternal */
template<NodeType node>
bool tau_term_bdd<node>::subset(const refs& small, const refs& big) {
	if ( big.size() < small.size() ||
		am_cmp(abs(big[big.size()-1]), abs(small[0])) ||
		am_cmp(abs(small[small.size()-1]), abs(big[0])))
		return false;
	for (const ref& t : small) if (!hasbc(big, t, am_cmp)) return false;
	return true;
}

/** @internal @copydoc tau_term_bdd::abs(ref) @endinternal */
template<NodeType node>
tau_term_bdd<node>::ref tau_term_bdd<node>::abs(ref x) {
	return x.inv = false, x;
}

/** @internal @copydoc tau_term_bdd::collect_live_refs(std::unordered_set<tref>&) @endinternal */
template<NodeType node>
void tau_term_bdd<node>::collect_live_refs(std::unordered_set<tref>& keep) {
	for (const auto& [bn, _] : bintree<tau_bdd_node<node>>::M())
		if (bn->value.v) keep.insert(bn->value.v);
#ifdef TAU_CACHE
	// Pin, don't prune: last_order must keep matching whatever order a
	// caller passes, or the next sync_order_cache() call would see a
	// mismatch and clear_caches() all five tables -- defeating the
	// pruning done for ex_memo/quant_memo by prune_caches(). This costs
	// one (typically small) variable subtree per variable in the order
	// currently in use.
	for (const auto& [k, _] : last_order) keep.insert(k);
#endif
}

/** @internal @copydoc tau_term_bdd::collect_with_tau(std::unordered_set<tref>&) @endinternal */
template<NodeType node>
void tau_term_bdd<node>::collect_with_tau(std::unordered_set<tref>& keep) {
	const auto& universe = tau_term_bdd_handle<node>::U;
	const std::unordered_set<tref> roots = keep;
	for (;;) {
		const size_t ids = universe.size();
		// The BDD store first: the atoms of the nodes it frees are then
		// neither anchored nor named by collect_live_refs.
		tau_term_bdd::gc();
		std::unordered_set<tref> next = roots;
		collect_live_refs(next);
		bintree<node>::gc(next);
		// gc() leaves next holding every survivor when it swept; keep
		// that set for the caller (see api::reset) unless a later round
		// sweeps again
		if (next.size() == bintree<node>::node_count()) keep = std::move(next);
		// The Tau sweep drops the U entries of the BDD_IDs it freed, so
		// their diagrams lost their last handle: sweep both again.
		if (universe.size() == ids) return;
	}
}

template<NodeType node>
tau_term_bdd_handle<node>::universe_t& tau_term_bdd_handle<node>::U =
	bintree<node>::template create_cache<universe_t>();

/** @internal @copydoc tau_term_bdd_handle::tau_term_bdd_handle(ref) @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::tau_term_bdd_handle(ref x) {
	h = tbdd::geth(x.b);
	inv = x.inv;
}

/** @internal @copydoc tau_term_bdd_handle::build(tref, const order&) @endinternal */
template<NodeType node>
tau_term_bdd_handle<node> tau_term_bdd_handle<node>::build(tref term, const order& o) {
	return term_handle(tbdd::build_bdd(term, o));
}

/** @internal @copydoc tau_term_bdd_handle::convert_to_tau_node(term_handle, size_t) @endinternal */
template<NodeType node>
tref tau_term_bdd_handle<node>::convert_to_tau_node(term_handle handle, size_t term_type) {
	using tau = tree<node>;

	static size_t bdd_id = 0;
	tref tau_node = tau::get_typed(tau::bf, tau::get_typed(tau::BDD_ID,
		tau::get_num(bdd_id), term_type), term_type);
	// Increment id for unique node creation
	++bdd_id;
	// Save connection in U
	U.emplace(tau_node, handle);
	return tau_node;
}

/** @internal @copydoc tau_term_bdd_handle::convert_to_tau_node(tref, const order&) @endinternal */
template<NodeType node>
tref tau_term_bdd_handle<node>::convert_to_tau_node(tref term, const order& o) {
	return convert_to_tau_node(build(term, o), find_ba_type<node>(term));
}

/** @internal @copydoc tau_term_bdd_handle::convert_to_handle(tref) @endinternal */
template<NodeType node>
std::optional<typename tau_term_bdd_handle<node>::term_handle>
tau_term_bdd_handle<node>::convert_to_handle(tref tau_node) {
	// U's keys are standalone nodes (no right sibling), but a node taken
	// from inside a tree carries its right sibling, so trim it first.
	auto it = U.find(tree<node>::trim_right_sibling(tau_node));
	DBG(assert(it != U.end()));
	if (it != U.end()) return it->second;
	return std::nullopt;
}

/** @internal @copydoc tau_term_bdd_handle::to_tau_term(size_t) const @endinternal */
template<NodeType node>
tref tau_term_bdd_handle<node>::to_tau_term(size_t term_type) const {
	return tbdd::to_tau_term(get(), term_type);
}

/** @internal @copydoc tau_term_bdd_handle::bdd_and(term_handle, const order&) const @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::term_handle tau_term_bdd_handle<node>::
bdd_and(term_handle other, const order& o) const {
	return term_handle(tbdd::bdd_and(get(), other.get(), o));
}

/** @internal @copydoc tau_term_bdd_handle::bdd_or(term_handle, const order&) const @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::term_handle tau_term_bdd_handle<node>::
bdd_or(term_handle other, const order& o) const {
	return term_handle(tbdd::bdd_or(get(), other.get(), o));
}

/** @internal @copydoc tau_term_bdd_handle::bdd_not() const @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::term_handle tau_term_bdd_handle<node>::bdd_not() const {
	return term_handle(h, !inv);
}

/** @internal @copydoc tau_term_bdd_handle::bdd_and_many(const term_handles&, const order&) @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::term_handle tau_term_bdd_handle<node>::
bdd_and_many(const term_handles& bdds, const order& o) {
	std::vector<ref> refs;
	refs.reserve(bdds.size());
	for (const term_handle& b : bdds) refs.emplace_back(b.get());
	return term_handle(tbdd::bdd_and_many(std::move(refs), o));
}

/** @internal @copydoc tau_term_bdd_handle::bdd_or_many(const term_handles&, const order&) @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::term_handle tau_term_bdd_handle<node>::
bdd_or_many(const term_handles& bdds, const order& o) {
	std::vector<ref> refs;
	refs.reserve(bdds.size());
	for (const term_handle& b : bdds) refs.emplace_back(b.get());
	return term_handle(tbdd::bdd_or_many(std::move(refs), o));
}

/** @internal @copydoc tau_term_bdd_handle::bdd_ex(const trefs&, const order&) const @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::term_handle tau_term_bdd_handle<node>::
bdd_ex(const trefs& v, const order& o) const {
	return term_handle(tbdd::bdd_ex(get(), v, o));
}

/** @internal @copydoc tau_term_bdd_handle::bdd_all(const trefs&, const order&) const @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::term_handle tau_term_bdd_handle<node>::
bdd_all(const trefs& v, const order& o) const {
	return term_handle(tbdd::bdd_all(get(), v, o));
}

/** @internal @copydoc tau_term_bdd_handle::bdd_quant(const quants&, const order&) const @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::term_handle tau_term_bdd_handle<node>::
bdd_quant(const quants& q, const order& o) const {
	return term_handle(tbdd::bdd_quant(get(), q, o));
}

/** @internal @copydoc tau_term_bdd_handle::bdd_ite(term_handle, term_handle, const order&) const @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::term_handle tau_term_bdd_handle<node>::
bdd_ite(term_handle g, term_handle h, const order& o) const {
	return term_handle(tbdd::bdd_ite(get(), g.get(), h.get(), o));
}

/** @internal @copydoc tau_term_bdd_handle::bdd_compose(tref, term_handle, const order&) const @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::term_handle tau_term_bdd_handle<node>::
bdd_compose(tref xi, term_handle g, const order& o) const {
	return term_handle(tbdd::bdd_compose(get(), xi, g.get(), o));
}

/** @internal @copydoc tau_term_bdd_handle::bdd_compose(const std::vector<std::pair<tref, term_handle>>&, const order&) const @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::term_handle tau_term_bdd_handle<node>::
bdd_compose(const std::vector<std::pair<tref, term_handle>>& subs, const order& o) const {
	typename tbdd::subs_t raw;
	raw.reserve(subs.size());
	for (const auto& [v, th] : subs) raw.emplace_back(v, th.get());
	return term_handle(tbdd::bdd_compose(get(), std::move(raw), o));
}

/** @internal @copydoc tau_term_bdd_handle::substitute(tref, tref, term_handle, const order&) @endinternal */
template<NodeType node>
tref tau_term_bdd_handle<node>::substitute(tref formula, tref var,
	term_handle with, const order& o) {
	using tau = tree<node>;
	auto subst = [&](tref n) -> tref {
		if (!tau::get(n).is(tau::bf)) return n;
		// Keys in U are standalone nodes; a BDD node that is not the
		// last child of its parent still carries its right sibling,
		// so trim it or the lookup misses and the node is skipped.
		auto it = U.find(tau::trim_right_sibling(n));
		if (it == U.end()) return n;
		term_handle result = it->second.bdd_compose(var, with, o);
		return convert_to_tau_node(result, find_ba_type<node>(n));
	};
	return pre_order<node>(formula).apply_until_change(subst);
}

/** @internal @copydoc tau_term_bdd_handle::get() const @endinternal */
template<NodeType node>
tau_term_bdd_handle<node>::ref tau_term_bdd_handle<node>::get() const {
	return ref(h->get(), inv);
}

/** @internal @copydoc tau_term_bdd_handle::operator==(const tau_term_bdd_handle&) const @endinternal */
template<NodeType node>
bool tau_term_bdd_handle<node>::operator==(const tau_term_bdd_handle& other) const {
	return get() == other.get();
}

/** @internal @copydoc tau_term_bdd_handle::operator!=(const tau_term_bdd_handle&) const @endinternal */
template<NodeType node>
bool tau_term_bdd_handle<node>::operator!=(const tau_term_bdd_handle& other) const {
	return !(*this == other);
}

/** @internal @copydoc tau_term_bdd_handle::get_free_tau_vars_impl(tref, subtree_set<node>&, bdd_fv_cache_t&) @endinternal */
template<NodeType node>
void tau_term_bdd_handle<node>::get_free_tau_vars_impl(
	tref bdd_tref, subtree_set<node>& merged, bdd_fv_cache_t& cache) {
	using tau = tree<node>;
	// BDD nodes are hash-consed and heavily shared; an unguarded
	// recursion revisits a node once per path (worst-case exponential).
	// Iterate with a visited set instead.
	std::vector<tref> stack{ bdd_tref };
	std::unordered_set<tref> visited;
	while (!stack.empty()) {
		tref t = stack.back(); stack.pop_back();
		if (!t || !visited.insert(t).second) continue;
		if (auto it = cache.find(t); it != cache.end()) {
			const trefs& cached = *it->second.sp;
			merged.insert(cached.begin(), cached.end());
			continue;
		}
		const auto& bn = bintree<tau_bdd_node<node>>::get(t);
		const trefs& v_fvs = get_free_vars<node>(
			tau::get(tau::bf, bn.value.v));
		merged.insert(v_fvs.begin(), v_fvs.end());
		stack.push_back(bn.l);
		stack.push_back(bn.r);
	}
}

/** @internal @copydoc tau_term_bdd_handle::get_free_tau_vars(tref) @endinternal */
template<NodeType node>
const trefs& tau_term_bdd_handle<node>::get_free_tau_vars(tref bdd_tref) {
	static const trefs no_free_vars{};
	if (!bdd_tref) return no_free_vars;
	// Cache: BDD node -> interned free-var set (deduped with get_free_vars via
	// intern_free_vars). Unconditional (not TAU_CACHE-gated) so the returned
	// reference has stable storage.
	// The keys are nodes of the BDD store and the values Tau trefs, so each
	// side registers with the collector of its own store: create_cache on
	// one store would mark the other's trefs as its own nodes.
	static bdd_fv_cache_t cache;
	static const bool registered = [] {
		{
			std::unique_lock lock(tbdd::mutex());
			tbdd::gc_callbacks.push_back(
				[](const std::unordered_set<tref>& kept) {
					std::erase_if(cache, [&](const auto& e) {
						return !kept.contains(e.first); });
				});
		}
		{
			// the variables may be sibling-trimmed copies no atom holds
			std::unique_lock lock(bintree<node>::mutex());
			bintree<node>::gc_expand_callbacks.push_back(
				[](const std::unordered_set<tref>& reached,
					std::unordered_set<tref>& mark)
				{
					for (const auto& [_, vars] : cache)
						vars.for_each_tref([&](tref v) {
							if (!reached.contains(v)) mark.insert(v);
						});
				});
		}
		return true;
	}();
	(void)registered;
	if (auto it = cache.find(bdd_tref); it != cache.end())
		return *it->second.sp;
	subtree_set<node> merged;
	get_free_tau_vars_impl(bdd_tref, merged, cache);
	trefs fv(merged.begin(), merged.end());
	auto [it, _] = cache.emplace(bdd_tref, intern_free_vars(std::move(fv)));
	return *it->second.sp;
}

} // namespace idni::tau_lang

/** @internal @copydoc std::hash<idni::tau_lang::tau_bdd_node<T>>::operator()(auto&) const @endinternal */
template<typename T>
size_t std::hash<idni::tau_lang::tau_bdd_node<T>>::operator()(auto& n) const {
	return static_cast<size_t>(n.hash);
}

/** @internal @copydoc std::hash<idni::tau_lang::tau_bdd_ref<T>>::operator()(auto&) const @endinternal */
template<typename T>
size_t std::hash<idni::tau_lang::tau_bdd_ref<T>>::operator()(auto& r) const {
	std::uint64_t seed = 0;
	// r.b is a node of the BDD store, not of the Tau tree. The two node types
	// differ in size, so the hash of the Tau tree would read past the node.
	idni::hash_combine(seed,
		idni::hash_tref<idni::tau_lang::tau_bdd_node<T>>()(r.b), r.inv);
	return static_cast<size_t>(seed);
}

/** @internal @copydoc std::hash<std::array<idni::tau_lang::tau_bdd_ref<T>, 2>>::operator()(auto&) const @endinternal */
template<typename T>
size_t std::hash<std::array<idni::tau_lang::tau_bdd_ref<T>, 2>>::operator()(auto& a) const {
	std::uint64_t seed = 0;
	idni::hash_combine(seed, a[0], a[1]);
	return static_cast<size_t>(seed);
}

/** @internal @copydoc std::hash<std::array<idni::tau_lang::tau_bdd_ref<T>, 3>>::operator()(auto&) const @endinternal */
template<typename T>
size_t std::hash<std::array<idni::tau_lang::tau_bdd_ref<T>, 3>>::operator()(auto& a) const {
	std::uint64_t seed = 0;
	idni::hash_combine(seed, a[0], a[1], a[2]);
	return static_cast<size_t>(seed);
}

/** @internal @copydoc std::hash<idni::tau_lang::term_handle<T>>::operator()(auto&) const @endinternal */
template<typename T>
size_t std::hash<idni::tau_lang::term_handle<T>>::operator()(auto& th) const {
	std::uint64_t seed = 0;
	// th.h holds a node of the BDD store, as tau_bdd_ref::b does.
	idni::hash_combine(seed,
		idni::hash_htree<idni::tau_lang::tau_bdd_node<T>>()(th.h), th.inv);
	return static_cast<size_t>(seed);
}

#endif //TAU_TAU_BDD_TMPL_H
