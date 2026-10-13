// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file blast.tmpl.h
 * @brief Template implementations for blast.h. Included by blast.h. blast.h
 * says what `DECIDE_FINITE` means; the comments here say how the sweep is
 * built.
 *
 * THE ENUMERATION, one per query. Every bound variable of the canonical
 * query — a formula binder's variable or a chain's subscript — is ranked
 * `r ∈ 0..R−1` by first occurrence in pre-order, and its bit `i` is the
 * library variable `i·R + r + 1`: slice-major, so that an equation's `⋀ᵢ`
 * stays linear (§7). A constant is read against the same enumeration: its
 * bit `i` is bit `i` of `pack_finite_bits`, atom `i` of the type. Canonical
 * ids make one rank per variable node sound: sibling scopes that share an
 * id share its bits, and each quantifies them before the two are combined;
 * an outer id exceeds every id below it, so no scope shadows another.
 *
 * THE BUDGET: the universe `V` is append-only, so its growth since the
 * sweep began is the sweep's allocation count. The universe's node cap
 * stops it at `ctx.qbf_node_max`: the insertion that would pass the cap
 * stores nothing and raises the cap's flag, every memoised operation then
 * answers at once, the walk stops at its next node, and the sweep returns
 * nothing. A FAIL stops the walk the same way.
 *
 * TWO MEMOS local to the call, formula node → BDD and term node → its
 * slices, so a shared subformula is blasted once: a node's BDD is a function
 * of its variables' bits, which are fixed for the sweep.
 *
 * A variable's bit is minted with the engine's `add`, not with `bit`, which
 * also names the variable in the library's `var_dict` and accepts ids only
 * in sequence; the sweep's ids name nothing.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__BLAST_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__BLAST_TMPL_H__

#include <vector>

namespace idni::tau_lang::anti_prenexing {

namespace blast_detail {

using engine    = bdd<Bool, sweep_options>;
using handle    = bdd_handle<Bool, sweep_options>;
using sweep_bdd = hbdd<Bool, sweep_options>;
/// A term's BDDs, slice `i` for its bit `i`.
using slices    = std::vector<sweep_bdd>;

/// The universe's node cap for one sweep, the previous cap restored after.
/// The cap's flag is lowered at both ends, so each sweep starts unstopped.
struct node_cap_scope {
	const size_t saved = engine::node_cap;
	explicit node_cap_scope(size_t cap) {
		engine::node_cap = cap;
		engine::node_cap_reached = false;
	}
	~node_cap_scope() {
		engine::node_cap = saved;
		engine::node_cap_reached = false;
	}
};

/// The longest ∧-chain the sweep folds pairwise: a short chain keeps the
/// fold's memoised pairs.
inline constexpr size_t pairwise_and_max = 4;

/// The load factor of the engine's node and conjunction tables, half the
/// default: both grow to millions of entries, where every node a lookup
/// passes is a cache miss, so sparser buckets pass fewer.
inline constexpr float sweep_table_load_factor = 0.5f;

/// One sweep: its enumeration and the conversion's rules, each memoised per
/// node.
template <NodeType node>
struct sweeper {
	using tau = tree<node>;

	const ba_type_id type;
	const size_t width;
	const subtree_unordered_map<node, size_t>& rank;
	subtree_unordered_map<node, sweep_bdd> formulas;
	subtree_unordered_map<node, slices> terms;
	/// What a stopped walk hands back for a term; nothing reads it.
	const slices stub;

	sweeper(ba_type_id type, size_t width,
		const subtree_unordered_map<node, size_t>& rank)
		: type(type), width(width), rank(rank),
		  stub(width, handle::hfalse) {}

	/// Is the walk over: a FAIL met the call, or the cap is reached? No
	/// result of a stopped walk is read.
	static bool stopped() {
		return call_failed() || engine::node_cap_reached;
	}

	/// A node carrying a BA type of its own that is not the query's; the
	/// untyped id `0` is of it, as `is_pure_term` reads it.
	bool foreign(tref m) const {
		const ba_type_id t = tree<node>::get(m).get_ba_type();
		return t != 0 && t != type;
	}

	/// The library variable of bit `i` of the bound variable `v`. A
	/// variable the enumeration did not rank is free, which the contract
	/// excludes: a FAIL, with variable 1 standing in for a result nothing
	/// reads.
	uint_t id(tref v, size_t i) const {
		const auto it = rank.find(v);
		if (it == rank.end()) {
			fail<node>();
			return 1;
		}
		return static_cast<uint_t>(i * rank.size() + it->second + 1);
	}

	/// `BIT_BLAST`'s `FAIL` (§7) at a formula node and at a term node: the
	/// call fails, which stops the walk.
	sweep_bdd fail_formula() const { fail<node>(); return handle::hfalse; }
	const slices& fail_term() const { fail<node>(); return stub; }

	sweep_bdd formula(tref n);
	const slices& term(tref n);
};

template <NodeType node>
sweep_bdd sweeper<node>::formula(tref n) {
	if (stopped()) return handle::hfalse;
	if (auto it = formulas.find(n); it != formulas.end()) return it->second;
	const tau& t = tau::get(n);
	sweep_bdd r;
	if (t.equals_T()) r = handle::one();
	else if (t.equals_F()) r = handle::zero();
	else if (t.child_is(tau::wff_neg)) r = ~formula(t[0].first());
	else if (t.child_is(tau::wff_and)) {
		// A pairwise fold over a long chain can build intermediate
		// conjunctions far larger than the result, which the n-ary
		// conjunction never builds.
		const trefs ms = members<node>(n);
		std::vector<sweep_bdd> bs;
		bs.reserve(ms.size());
		for (tref m : ms) bs.push_back(formula(m));
		if (bs.size() > pairwise_and_max) r = handle::and_many(bs);
		else for (const sweep_bdd& b : bs) r = !r ? b : r & b;
	} else if (t.child_is(tau::wff_or)) {
		for (tref m : t[0].children()) {
			const sweep_bdd b = formula(m);
			r = !r ? b : r | b;
		}
	} else if (is_child_quantifier<node>(n)) {
		const tref v = binder_var<node>(n);
		if (foreign(v)) return fail_formula();
		std::vector<uint_t> bits(width);
		for (size_t i = 0; i < width; ++i) bits[i] = id(v, i);
		r = formula(binder_body<node>(n))->quantify(std::move(bits),
			binder_kind<node>(n) == tau_term_bdd<node>::all);
	} else if (t.child_is(tau::bf_eq)) {
		// The general form `⋀ᵢ (⟦l⟧ᵢ ↔ ⟦r⟧ᵢ)`: a swallowed unit's body is
		// not in zero form (§7).
		const slices& ls = term(t[0].first());
		const slices& rs = term(t[0].second());
		slices eqs(width);
		for (size_t i = 0; i < width; ++i)
			eqs[i] = ~(ls[i] ^ rs[i]);
		r = handle::and_many(eqs);
	} else return fail_formula();
	return formulas.emplace(n, r).first->second;
}

template <NodeType node>
const slices& sweeper<node>::term(tref n) {
	if (stopped()) return stub;
	if (auto it = terms.find(n); it != terms.end()) return it->second;
	const tau& t = tau::get(n);
	if (!t.is(tau::bf) || foreign(n) || foreign(t.first()))
		return fail_term();
	const tau& a = t[0];
	slices s(width);
	if (a.is(tau::variable)) {
		for (size_t i = 0; i < width; ++i)
			s[i] = handle::get(engine::add(id(t.first(), i),
				engine::T, engine::F));
	} else if (a.is(tau::bf_t) || a.is(tau::bf_f)) {
		s.assign(width, a.is(tau::bf_t) ? handle::one() : handle::zero());
	} else if (a.is_ba_constant()) {
		const auto bits = pack_finite_bits<node>(type, n);
		if (!bits) return fail_term();
		for (size_t i = 0; i < width; ++i)
			s[i] = (*bits)[i] ? handle::one() : handle::zero();
	} else if (a.is(tau::bf_neg)) {
		const slices& x = term(a.first());
		for (size_t i = 0; i < width; ++i) s[i] = ~x[i];
	} else if (a.is(tau::bf_and) || a.is(tau::bf_or) || a.is(tau::bf_xor)) {
		const bool conj = a.is(tau::bf_and), disj = a.is(tau::bf_or);
		auto op = [conj, disj](const sweep_bdd& l, const sweep_bdd& r) {
			return conj ? l & r : disj ? l | r : l ^ r;
		};
		bool first = true;
		for (tref m : a.children()) {
			const slices& x = term(m);
			for (size_t i = 0; i < width; ++i)
				s[i] = first ? x[i] : op(s[i], x[i]);
			first = false;
		}
	} else if (a.is(tau::bf_fall) || a.is(tau::bf_fex)) {
		// The whole chain at once: slice `i` sees bit `i` of a subscript
		// alone, and the subscripts go innermost first (§7).
		const auto [prefix, body] = strip_chain<node>(n);
		for (const auto& q : prefix)
			if (foreign(q.first)) return fail_term();
		const slices& x = term(body);
		for (size_t i = 0; i < width; ++i) {
			sweep_bdd b = x[i];
			// Neighbouring subscripts of one kind commute, so each
			// run of them is quantified in one pass.
			for (auto q = prefix.rbegin(); q != prefix.rend();) {
				const auto kind = q->second;
				std::vector<uint_t> ids;
				for (; q != prefix.rend() && q->second == kind; ++q)
					ids.push_back(id(q->first, i));
				b = b->quantify(std::move(ids),
					kind == tau_term_bdd<node>::all);
			}
			s[i] = b;
		}
	} else return fail_term();
	return terms.emplace(n, std::move(s)).first->second;
}

/// A sweep's verdict on its query, and on the query's DUAL: the query with
/// its outermost run of one binder kind flipped, null when it has none.
struct swept {
	bool truth;
	tref dual;
	bool dual_truth;
};

/// The sweep over the canonical query `k`, or nothing when its bits need
/// more ids than the universe has, it outgrew `ctx.qbf_node_max`, a FAIL
/// stopped it, or the full-table flag stood.
template <NodeType node>
std::optional<swept> sweep(tref k, const ctx<node>& c) {
	using tau = tree<node>;
	DBG(assert(pack_type_is_finite<node>(c.type));)
	// While the full-table flag stands every memoised operation answers F,
	// so no sweep could be read; a unit-of-work boundary lowers it, never a
	// sweep.
	if (bdd_node_table_exhausted) return std::nullopt;
	[[maybe_unused]] static const bool initialised = [] {
		bdd_init<Bool, sweep_options>();
		engine::Mn.max_load_factor(sweep_table_load_factor);
		engine::and_memo.max_load_factor(sweep_table_load_factor);
		return true;
	}();
	subtree_unordered_map<node, size_t> rank;
	auto enumerate = [&rank](tref m) {
		if (is_logical_or_functional_quant<node>(m))
			rank.try_emplace(tau::trim(m), rank.size());
		return true;
	};
	pre_order<node>(k).visit_unique(enumerate);
	const size_t width = pack_finite_width<node>(c.type);
	if (width == 0) return std::nullopt;
	// The library checks an id against the shift width in Debug alone.
	if (width * rank.size() >= size_t(1) << sweep_options.shiftW)
		return std::nullopt;
	sweeper<node> s(c.type, width, rank);
	// `k` is closed, so its outermost run of one binder kind needs no
	// abstraction: under ∀ it holds iff the run's body is 1, under ∃
	// unless the body is 0. The same body decides the dual.
	using tbdd = tau_term_bdd<node>;
	auto is_all = [](tref q) { return binder_kind<node>(q) == tbdd::all; };
	const bool universal = is_child_quantifier<node>(k) && is_all(k);
	block run;
	tref body = k;
	while (is_child_quantifier<node>(body) && is_all(body) == universal) {
		if (s.foreign(binder_var<node>(body))) {
			fail<node>();
			return std::nullopt;
		}
		run.push_back(tau::trim_right_sibling(binder_var<node>(body)));
		body = tau::trim_right_sibling(binder_body<node>(body));
	}
	const node_cap_scope cap(engine::V.size() + c.qbf_node_max);
	const sweep_bdd r = s.formula(body);
	// A table that filled meanwhile leaves the result unread too.
	if (s.stopped() || bdd_node_table_exhausted) return std::nullopt;
	const bool one = r->is_one(), nonzero = !r->is_zero();
	if (run.empty()) return swept{ one, nullptr, one };
	return swept{ universal ? one : nonzero,
		rewrap<node>(body, run, universal ? tbdd::ex : tbdd::all),
		universal ? nonzero : one };
}

} // namespace blast_detail

template <NodeType node>
std::optional<bool> decide_finite(tref k, ctx<node>& c) {
	if (const auto r = lookup<node, table::qbf_memo>(k)) return *r;
	// Constant before exponential (invariant 8): an earlier fallback's
	// verdict decides without a sweep; a cached `unknown` is a miss, since
	// the sweep may still succeed.
	if (const auto a = lookup<node, table::solver_memo>(k);
		a && *a != answer::unknown) return *a == answer::sat;
	// A CHECK POINT (§3): past the limit, or after a FAIL, nothing is swept
	// or recorded.
	if (call_should_stop<node>()) return std::nullopt;
	if (const auto r = blast_detail::sweep<node>(k, c)) {
		store<node, table::qbf_memo>(k, r->truth);
		// The key is the dual itself and the value its own truth, so no
		// lookup can read a wrong answer; it is the `∃` key that
		// `query_or_rewrap` builds for the closing it asks next.
		if (r->dual) store<node, table::qbf_memo>(r->dual, r->dual_truth);
		return r->truth;
	}
	// FAIL aborts the call: no budget miss for ASK to make up (§7).
	if (call_failed()) return std::nullopt;
	const answer a = ask<node>(k, c.type);
	if (a != answer::unknown) return a == answer::sat;
	taint<node>();
	return std::nullopt;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__BLAST_TMPL_H__
