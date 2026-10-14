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
 * stays linear (§7), and slice `i` holds bit `i` of every variable that
 * wide. A constant is read against the same enumeration: its bit `i` is bit
 * `i` of `pack_finite_bits` of its type, atom `i` of the type. Canonical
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
 * MEMOS local to the call, formula node → BDD and, per type read, term node
 * → its slices and operand pair → the borrows of their difference and their
 * comparison, so a shared subformula is read once: a node's BDD is a
 * function of its variables' bits, which are fixed for the sweep.
 *
 * A variable's bit is minted with the engine's `add`, not with `bit`, which
 * also names the variable in the library's `var_dict` and accepts ids only
 * in sequence; the sweep's ids name nothing.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__BLAST_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__BLAST_TMPL_H__

#include <algorithm>
#include <unordered_map>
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

	/// One type as the sweep reads it, at its width: the slices of every
	/// term node read under it.
	struct reading {
		ba_type_id type;
		size_t width;
		/// What a stopped walk hands back for a term; nothing reads it.
		slices stub;
		subtree_unordered_map<node, slices> terms;
		/// `s ⊟ t`'s borrows per operand pair `(s, t)`, built by a
		/// subtraction; the last one also serves the pair's comparisons.
		std::unordered_map<std::pair<tref, tref>, slices,
			tref_pair_hash<node>,
			subtree_pair_equal<node, tref>> borrows;
		/// `s < t` per operand pair `(s, t)` read before any subtraction
		/// built its borrows: for `s < t`, `t ≤ s`, `min` and `max`.
		std::unordered_map<std::pair<tref, tref>, sweep_bdd,
			tref_pair_hash<node>,
			subtree_pair_equal<node, tref>> comparisons;
	};

	const subtree_unordered_map<node, size_t>& rank;
	finite_types<node> types;
	linear_arithmetic<sweep_bdd> arith{ handle::zero(), handle::one() };
	subtree_unordered_map<node, sweep_bdd> formulas;
	/// Node-based, so a reading stays put while another one opens.
	std::unordered_map<ba_type_id, reading> readings;

	explicit sweeper(const subtree_unordered_map<node, size_t>& rank)
		: rank(rank) {}

	/// Is the walk over: a FAIL met the call, or the cap is reached? No
	/// result of a stopped walk is read.
	static bool stopped() {
		return call_failed() || engine::node_cap_reached;
	}

	/// The width the type @p t is read at: 0 for one the sweep does not
	/// read — untyped, not finite, or of another algebra than the query's.
	size_t width_of(ba_type_id t) {
		return types.admits(t) ? pack_finite_width<node>(t) : 0;
	}

	/// The reading of the type @p t, opened on first use; null for a type
	/// the sweep does not read.
	reading* read_as(ba_type_id t) {
		if (auto it = readings.find(t); it != readings.end())
			return &it->second;
		const size_t width = width_of(t);
		if (width == 0) return nullptr;
		return &readings.emplace(t, reading{ t, width,
			slices(width, handle::hfalse), {}, {}, {} }).first->second;
	}

	/// A node carrying a type of its own other than the reading's: a
	/// foreign-typed subterm (§1 PURE). The untyped id `0` is of it.
	static bool foreign(tref m, const reading& r) {
		const ba_type_id t = tree<node>::get(m).get_ba_type();
		return t != 0 && t != r.type;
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
	const slices& fail_term(const reading& r) const {
		fail<node>();
		return r.stub;
	}

	/// The borrows of `s ⊟ t` under @p r, `b_0` to `b_n`.
	const slices& borrows(tref s, tref t, reading& r) {
		if (auto it = r.borrows.find({ s, t }); it != r.borrows.end())
			return it->second;
		return r.borrows.emplace(std::pair{ s, t }, arith.borrows(
			term(s, r), term(t, r), r.width + 1)).first->second;
	}

	/// `s < t` under @p r: the pair's last borrow when a subtraction built
	/// its chain, else built from the top bit down.
	sweep_bdd less(tref s, tref t, reading& r) {
		if (auto it = r.borrows.find({ s, t }); it != r.borrows.end())
			return it->second.back();
		if (auto it = r.comparisons.find({ s, t });
			it != r.comparisons.end()) return it->second;
		return r.comparisons.emplace(std::pair{ s, t },
			arith.less(term(s, r), term(t, r))).first->second;
	}

	sweep_bdd formula(tref n);
	const slices& term(tref n, reading& r);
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
		const size_t width = width_of(tau::get(v).get_ba_type());
		if (width == 0) return fail_formula();
		std::vector<uint_t> bits(width);
		for (size_t i = 0; i < width; ++i) bits[i] = id(v, i);
		r = formula(binder_body<node>(n))->quantify(std::move(bits),
			binder_kind<node>(n) == tau_term_bdd<node>::all);
	} else if (t.child_is(tau::bf_eq)) {
		// The general form `⋀ᵢ (⟦l⟧ᵢ ↔ ⟦r⟧ᵢ)` at the atom's value type:
		// a swallowed unit's body is not in zero form (§7).
		reading* a = read_as(find_ba_type<node>(n));
		if (!a) return fail_formula();
		const slices& ls = term(t[0].first(), *a);
		const slices& rs = term(t[0].second(), *a);
		slices eqs(a->width);
		for (size_t i = 0; i < a->width; ++i)
			eqs[i] = ~(ls[i] ^ rs[i]);
		r = handle::and_many(eqs);
	} else if (is_order_atom<node>(n)) {
		reading* a = read_as(find_ba_type<node>(n));
		if (!a) return fail_formula();
		const tref ls = t[0].first(), rs = t[0].second();
		// `s ≤ t` is `¬(t < s)`.
		r = t.child_is(tau::bf_lt) ? less(ls, rs, *a)
			: ~less(rs, ls, *a);
	} else return fail_formula();
	return formulas.emplace(n, r).first->second;
}

template <NodeType node>
const slices& sweeper<node>::term(tref n, reading& r) {
	if (stopped()) return r.stub;
	if (auto it = r.terms.find(n); it != r.terms.end()) return it->second;
	const tau& t = tau::get(n);
	if (!t.is(tau::bf) || foreign(n, r) || foreign(t.first(), r))
		return fail_term(r);
	const tau& a = t[0];
	const size_t width = r.width;
	slices s(width);
	if (a.is(tau::variable)) {
		for (size_t i = 0; i < width; ++i)
			s[i] = handle::get(engine::add(id(t.first(), i),
				engine::T, engine::F));
	} else if (a.is(tau::bf_t) || a.is(tau::bf_f)) {
		s.assign(width, a.is(tau::bf_t) ? handle::one() : handle::zero());
	} else if (a.is_ba_constant()) {
		const auto bits = pack_finite_bits<node>(r.type, n);
		if (!bits) return fail_term(r);
		s = arith.constant(*bits);
	} else if (a.is(tau::bf_neg)) {
		const slices& x = term(a.first(), r);
		for (size_t i = 0; i < width; ++i) s[i] = ~x[i];
	} else if (a.is(tau::bf_and) || a.is(tau::bf_or) || a.is(tau::bf_xor)) {
		const bool conj = a.is(tau::bf_and), disj = a.is(tau::bf_or);
		auto op = [conj, disj](const sweep_bdd& l, const sweep_bdd& r) {
			return conj ? l & r : disj ? l | r : l ^ r;
		};
		bool first = true;
		for (tref m : a.children()) {
			const slices& x = term(m, r);
			for (size_t i = 0; i < width; ++i)
				s[i] = first ? x[i] : op(s[i], x[i]);
			first = false;
		}
	} else if (a.is(tau::bf_fall) || a.is(tau::bf_fex)) {
		// The whole chain at once: slice `i` sees bit `i` of a subscript
		// alone, and the subscripts go innermost first (§7).
		const auto [prefix, body] = strip_chain<node>(n);
		for (const auto& q : prefix)
			if (foreign(q.first, r)) return fail_term(r);
		const slices& x = term(body, r);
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
	} else if (a.is(tau::bf_cast)) {
		// The operand at its own type's width.
		reading* o = read_as(find_ba_type<node>(a.first()));
		if (!o) return fail_term(r);
		s = arith.cast(term(a.first(), *o), width);
	} else if (a.is(tau::bf_add)) {
		s = arith.add(term(a.first(), r), term(a.second(), r));
	} else if (a.is(tau::bf_sub)) {
		s = arith.difference(term(a.first(), r), term(a.second(), r),
			borrows(a.first(), a.second(), r));
	} else if (a.is(tau::bf_min) || a.is(tau::bf_max)) {
		const tref x = a.first(), y = a.second();
		const sweep_bdd lt = less(x, y, r);
		s = a.is(tau::bf_min) ? arith.select(lt, term(x, r), term(y, r))
			: arith.select(lt, term(y, r), term(x, r));
	} else if (a.is(tau::bf_mul) || a.is(tau::bf_div) || a.is(tau::bf_mod)
		|| a.is(tau::bf_shl) || a.is(tau::bf_shr))
	{
		// A symbolic multiplier, divisor or count, and a divisor of
		// 0, are FAIL: the guard admits none of them. A stopped walk's
		// stub reads as 0, which is no FAIL.
		const slices& x = term(a.first(), r);
		const slices& y = term(a.second(), r);
		if (stopped()) return r.stub;
		const auto c = arith.constant_of(y);
		if (a.is(tau::bf_mul)) {
			if (c) s = arith.multiply(x, *c);
			else if (const auto d = arith.constant_of(x))
				s = arith.multiply(y, *d);
			else return fail_term(r);
		} else if (!c) return fail_term(r);
		else if (a.is(tau::bf_shl) || a.is(tau::bf_shr)) {
			const size_t k = arith.count(*c, width);
			s = a.is(tau::bf_shl) ? arith.shift_left(x, k)
				: arith.shift_right(x, k);
		} else if (std::ranges::find(*c, true) == c->end())
			return fail_term(r);
		else {
			auto d = arith.divide(x, *c);
			s = std::move(a.is(tau::bf_div) ? d.quotient
				: d.remainder);
		}
	} else return fail_term(r);
	return r.terms.emplace(n, std::move(s)).first->second;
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
	size_t widest = 0;
	auto enumerate = [&rank, &widest](tref m) {
		if (!is_logical_or_functional_quant<node>(m)) return true;
		const tref v = tau::trim(m);
		if (rank.try_emplace(v, rank.size()).second)
			widest = std::max(widest, pack_finite_width<node>(
				tau::get(v).get_ba_type()));
		return true;
	};
	pre_order<node>(k).visit_unique(enumerate);
	// The library checks an id against the shift width in Debug alone.
	if (widest * rank.size() >= size_t(1) << sweep_options.shiftW)
		return std::nullopt;
	sweeper<node> s(rank);
	// `k` is closed, so its outermost run of one binder kind needs no
	// abstraction: under ∀ it holds iff the run's body is 1, under ∃
	// unless the body is 0. The same body decides the dual.
	using tbdd = tau_term_bdd<node>;
	auto is_all = [](tref q) { return binder_kind<node>(q) == tbdd::all; };
	const bool universal = is_child_quantifier<node>(k) && is_all(k);
	block run;
	tref body = k;
	while (is_child_quantifier<node>(body) && is_all(body) == universal) {
		if (s.width_of(tau::get(binder_var<node>(body)).get_ba_type())
			== 0)
		{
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

/// Does the routed query @p k hold LINEAR content (§1)? Every arithmetic
/// operator and order atom the router lets reach the sweep is LINEAR.
template <NodeType node>
bool holds_linear(tref k) {
	using tau = tree<node>;
	return tau::get(k).find_top([](tref m) {
		const tau& t = tau::get(m);
		return t.is(tau::bf_lt) || t.is(tau::bf_lteq)
			|| is_non_boolean_term<node>(m);
	}) != nullptr;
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
	// TODO (HIGH) restore the solver fallback for linear queries once the
	// guard estimates cost and the sweep's linear reading is optimised.
	if (!blast_detail::holds_linear<node>(k)) {
		const answer a = ask<node>(k);
		if (a != answer::unknown) return a == answer::sat;
	}
	taint<node>();
	return std::nullopt;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__BLAST_TMPL_H__
