// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file blast.tmpl.h
 * @brief Template implementations for blast.h. Included by blast.h. blast.h
 * says what `DECIDE_FINITE` means; the comments here say how the sweep is
 * built.
 *
 * THE ENUMERATION, one per query. Every bound variable of the canonical
 * query — a formula binder's variable or a chain's subscript — is ranked
 * `r ∈ 0..R−1` by first occurrence in pre-order. Two variables are JOINED
 * when one atom reads both. The bits of joined variables are slice-major,
 * in the order of their ranks, so that an equation's `⋀ᵢ` stays linear
 * (§7): slice `i` holds bit `i` of each. Other variables are not
 * interleaved, since a formula that compares each of them with constants
 * would remember between two slices what it has read of all of them. Only
 * those of one junction whose atoms pick out bits (`picks_bits`) are joined
 * as well: such atoms can tie bit `i` of one to bit `i` of another. The
 * groups of joined variables stand one after the other, near those they
 * share a junction with (`close_order`). An order changes the size of a
 * sweep, never its answer.
 * A constant is read against the same enumeration: its bit `i` is
 * digit `i` from the right of `pack_modular_bits`, atom `i`. Canonical
 * ids make one rank per variable node sound: sibling scopes that share an
 * id share its bits, and each quantifies them before the two are combined;
 * an outer id exceeds every id below it, so no scope shadows another.
 *
 * The same pass gives each rank its WIDTH `w(x)` (§7 NARROWING): bits at or
 * above it are F and never minted. A run's head reads the bounds its body
 * states on the run's variables, and `w(x)` is the greatest scope width over
 * every binder of `x`; a chain's subscript and the open run read the whole
 * type. Heads are told from the run's inner binders by an explicit set: a
 * sibling scope sharing an id is ranked before its own head is reached.
 *
 * THE BUDGET: the universe `V` is append-only, so its growth since the
 * sweep began is the sweep's allocation count. The universe's node cap
 * stops it at its budget, `ctx.qbf_node_max` for a closed sweep and
 * `ctx.qbf_open_node_max` for an open one: the insertion that would pass
 * the cap stores nothing and raises the cap's flag, every memoised
 * operation then answers at once, the walk stops at its next node, and the
 * sweep returns nothing. A FAIL stops the walk the same way, and so do the
 * call's time limit and a solver verdict, which the universe polls through
 * its stop hook.
 *
 * A BINDER RUN, neighbouring binders of one kind, is quantified in one
 * pass. Over a junction the quantifier meets the members: `∀` over `⋀` and
 * `∃` over `⋁` distribute, each member quantified alone; `∃X ⋀ mᵢ`, and
 * `∀X ⋁ mᵢ` as `¬∃X ⋀ ¬mᵢ`, take THE RELATIONAL PRODUCT. Its members split
 * into components that share no bit of `X`; within one, they are conjoined
 * one at a time by the engine's `and_exists`, each bit quantified as soon
 * as no member left holds it. The next member is the one that leaves the
 * fewest bits of `X` open in the product, then the one that quantifies
 * the most, then the first: the product's size follows its open bits. A
 * closed query's outermost run reads only the product's nonzero, which the
 * whole conjunction gives as well. They alternate under a doubling node
 * budget. A product is kept by its members and bits for this sweep.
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
#include "blast.h"
#include "backends/bdds/data_bdd.h"
#include "union_find.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <numeric>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

namespace blast_detail {

using engine    = bdd<Bool, sweep_options>;
using handle    = bdd_handle<Bool, sweep_options>;
using sweep_bdd = hbdd<Bool, sweep_options>;
/// A term's BDDs, slice `i` for its bit `i`.
using slices    = std::vector<sweep_bdd>;

/// The solver's turns in one `decide_finite` (§7), owned by it: what the stop
/// hook of its sweep reads to pose the next turn, the sweep's state left on
/// the stack.
template <NodeType node>
struct turns {
	using clock = std::chrono::steady_clock;
	/// The question, canonical.
	tref k;
	/// The solver has not given up. With an empty `solver_turns` it takes no
	/// turn and stays in play for the `ASK` after the sweep gave up.
	bool in_play;
	/// The number of the next turn.
	size_t next = 0;
	/// The length of the last turn posed.
	clock::duration length{};
	/// When the current sweep slice ends.
	clock::time_point slice_end{};
	/// The solver's verdict, once it gave one.
	std::optional<bool> verdict{};
	/// The algebra's message of a last turn its own bound ended.
	std::string cut_off{};

	bool take_turns() const { return in_play && !solver_turns.empty(); }

	/// Poses the next turn: a verdict, the next sweep slice when the turn
	/// ran out of time, else the solver gives up.
	void take() {
		length = next < solver_turns.size() ? solver_turns[next]
			: length * solver_turn_growth;
		++next;
		ask_turn t{ length };
		// A pure or LINEAR query, which the owner's decision for LINEAR
		// content suits.
		const answer a = ask<node>(k, closed_decision::linear, &t);
		if (a != answer::unknown) verdict = a == answer::sat;
		else if (t.out_of_time && !t.own_bound)
			slice_end = clock::now() + length * sweep_slice_factor;
		else {
			in_play = false;
			cut_off = std::move(t.message);
		}
	}
};

/// The turns of the `decide_finite` whose sweep runs; set for its length.
template <NodeType node>
inline turns<node>* running_turns = nullptr;

/// The stop hook of a sweep whose solver takes turns: the call's clock, and
/// once the current slice is used up, the solver's next turn. A verdict
/// stops the sweep; a solver that gave up leaves it running.
template <NodeType node>
bool stop_or_take_turn() {
	if (call_should_stop<node>()) return true;
	turns<node>& t = *running_turns<node>;
	if (!t.in_play || turns<node>::clock::now() < t.slice_end) return false;
	t.take();
	return t.verdict.has_value() || time_limit_expired();
}

/// The universe's node cap and the call's clock for one sweep, with the
/// solver's turns when @p t is given; the previous cap, stop hook, stop
/// flag, countdown and turns restored after. The cap's flag is lowered at
/// both ends, so each sweep starts unstopped.
template <NodeType node>
struct cap_and_clock_scope {
	const scoped_value<size_t> cap;
	const scoped_value<bool (*)()> hook;
	const scoped_value<bool> stopped{ engine::stopped_by_hook, false };
	const scoped_value<uint32_t> countdown{ engine::poll_countdown,
		engine::stop_poll_interval };
	const scoped_value<turns<node>*> in_turn;
	cap_and_clock_scope(size_t most, turns<node>* t)
		: cap(engine::node_cap, most), hook(engine::stop_hook,
			t ? &stop_or_take_turn<node> : &call_should_stop<node>),
		in_turn(running_turns<node>, t) { engine::node_cap_reached = false; }
	~cap_and_clock_scope() { engine::node_cap_reached = false; }
};

/// The longest ∧-chain the sweep folds pairwise: a short chain keeps the
/// fold's memoised pairs.
inline constexpr size_t pairwise_and_max = 4;

/// The canonical query's bound variables as the sweep reads them: the rank of
/// each, the width it is read at, and the library variables of its bits
/// (bit_places): no id may pass the universe's.
template <NodeType node>
struct enumeration : bit_places {
	subtree_unordered_map<node, size_t> rank;
	/// Per rank, `w(x)`.
	std::vector<size_t> width;
};

/// The variable the member @p m of a scope's body bounds, and the width the
/// bound gives it (§7 NARROWING): @p m read under `∃`, its complement when
/// @p universal. Nothing for another member.
template <NodeType node>
std::optional<std::pair<tref, size_t>> bound_of(tref m, bool universal) {
	using tau = tree<node>;
	const tref a = atom_of<node>(m);
	if (!is_order_atom<node>(a)) return std::nullopt;
	// `x < k` as it stands, else `¬(c < x)`.
	const bool upper = is_negated_atom<node>(m) == universal;
	const tau& lt = tau::get(a)[0];
	const tref x = upper ? lt.first() : lt.second();
	const tref c = upper ? lt.second() : lt.first();
	if (!tau::get(x).child_is(tau::variable)
		|| !tau::get(c)[0].is_ba_constant()) return std::nullopt;
	const tref v = tau::get(x).first();
	const ba_type_id type = tau::get(v).get_ba_type();
	if (find_ba_type<node>(a) != type) return std::nullopt;
	const auto bits = pack_modular_bits<node>(type, c);
	if (!bits) return std::nullopt;
	// `BL(c)` off the most significant set digit; `BL(k − 1)` is one less
	// when `k` is a power of two.
	const size_t p = bits->find('1');
	if (p == std::string::npos) return std::pair{ v, size_t{ 0 } };
	const bool power = bits->find('1', p + 1) == std::string::npos;
	return std::pair{ v, bits->size() - p - (upper && power) };
}

/// Does the term @p t pick bits out of a number: a mask, a shift by a constant, a division
/// by a power of two? Another product or division carries from one bit to the next.
template <NodeType node>
bool picks_bits(tref t) {
	using tau = tree<node>;
	const bool divides = is<node>(t, { tau::bf_div, tau::bf_mod });
	return (divides || is<node>(t, { tau::bf_and, tau::bf_or, tau::bf_shl, tau::bf_shr }))
		&& std::ranges::any_of(tau::get(t).get_children(), [&](tref c) {
			if (!tau::get(c)[0].is_ba_constant()) return false;
			if (!divides) return true;
			const auto bits = pack_modular_bits<node>(find_ba_type<node>(c), c);
			return bits && std::ranges::count(*bits, '1') == 1;
		});
}

/// Gives the bits of each rank of @p e, the enumeration of @p k, their places as the
/// file comment says, with room for the whole types, @p full per rank.
template <NodeType node>
void place_bits(enumeration<node>& e, tref k, const std::vector<size_t>& full) {
	using tau = tree<node>;
	auto ranks = [&](const trefs& vars) {
		std::vector<size_t> out;
		for (tref v : vars)
			if (const auto it = e.rank.find(v); it != e.rank.end())
				out.push_back(it->second);
		return out;
	};
	index_groups joined(e.rank.size());
	std::vector<bool> in_parts(e.rank.size(), false);
	// A chain of one connective is one junction, its links are none of their own.
	trefs junctions;
	subtree_unordered_set<node> links;
	auto visit = [&](tref m) {
		if (is_atomic_fm<node>(m)) {
			const auto read = ranks(tau::get(m).select_top(is<node, tau::variable>));
			for (size_t r : read) joined.join(r, read[0]);
			if (!read.empty() && tau::get(m).find_top(picks_bits<node>))
				in_parts[read[0]] = true;
			return false;
		}
		for (size_t nt : { size_t{ tau::wff_and }, size_t{ tau::wff_or } }) {
			if (!is_child<node>(m, nt)) continue;
			if (!links.contains(m)) junctions.push_back(m);
			for (tref c : tau::get(m)[0].get_children())
				if (is_child<node>(c, nt)) links.insert(c);
		}
		return true;
	};
	pre_order<node>(k).visit_unique(visit);
	// The library names no variable 0.
	e.lay_out(full, joined, junctions | std::views::transform([&](tref m) {
		return ranks(get_free_vars<node>(m)); }), 1, in_parts);
}

/// The enumeration of the canonical @p k, whose first @p open binders are
/// the open run (§7 DECIDE_FINITE_OPEN).
template <NodeType node>
enumeration<node> enumerate(tref k, size_t open) {
	using tau = tree<node>;
	enumeration<node> e;
	// Per rank: its type's width, and the last head that ranked it with its
	// position in that run, so that a bound finds its scope at once.
	std::vector<size_t> full, stamp, slot;
	auto rank_of = [&](tref v) {
		const auto [it, fresh] = e.rank.try_emplace(v, e.rank.size());
		if (fresh) {
			full.push_back(pack_modular_width<node>(
				tau::get(v).get_ba_type()));
			e.width.push_back(0);
			stamp.push_back(0);
			slot.push_back(0);
		}
		return it->second;
	};
	// A binder in this set is read with its run at the run's head. It only
	// saves the walk: a binder read twice gives the same width.
	subtree_unordered_set<node> inner;
	std::vector<size_t> run, scope;
	size_t heads = 0;
	bool root = true;
	auto visit = [&](tref m) {
		const bool at_root = std::exchange(root, false);
		if (is_functional_quantifier<node>(m)) {
			const size_t r = rank_of(tau::trim(m));
			e.width[r] = full[r];
			return true;
		}
		// An inner binder still lets the walk descend: the run's nested
		// scopes lie below it.
		if (!is_child_quantifier<node>(m) || inner.contains(m)) return true;
		const auto kind = binder_kind<node>(m);
		const bool universal = kind == tau_term_bdd<node>::all;
		++heads;
		run.clear();
		scope.clear();
		tref body = m;
		for (; is_child_quantifier<node>(body)
			&& binder_kind<node>(body) == kind;
			body = binder_body<node>(body))
		{
			if (body != m) inner.insert(body);
			const size_t r = rank_of(binder_var<node>(body));
			stamp[r] = heads, slot[r] = run.size();
			run.push_back(r), scope.push_back(full[r]);
		}
		// `members` splits either junction: the connective has to match.
		const trefs ms = is_child<node>(body,
			universal ? tau::wff_or : tau::wff_and)
			? members<node>(body) : trefs{ body };
		for (tref l : ms)
			if (const auto b = bound_of<node>(l, universal))
				if (const auto it = e.rank.find(b->first);
					it != e.rank.end() && stamp[it->second] == heads)
				{
					size_t& w = scope[slot[it->second]];
					w = std::min(w, b->second);
				}
		for (size_t j = 0; j < run.size(); ++j)
			e.width[run[j]] = std::max(e.width[run[j]],
				at_root && j < open ? full[run[j]] : scope[j]);
		return true;
	};
	pre_order<node>(k).visit_unique(visit);
	place_bits<node>(e, k, full);
	return e;
}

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
		/// built its borrows: for `s < t`, `min` and `max`.
		std::unordered_map<std::pair<tref, tref>, sweep_bdd,
			tref_pair_hash<node>,
			subtree_pair_equal<node, tref>> comparisons;
	};

	const enumeration<node>& e;
	finite_types<node> types;
	linear_arithmetic<sweep_bdd> arith{ handle::zero(), handle::one() };
	subtree_unordered_map<node, sweep_bdd> formulas;
	/// Node-based, so a reading stays put while another one opens.
	std::unordered_map<ba_type_id, reading> readings;

	explicit sweeper(const enumeration<node>& e) : e(e) {}

	/// Is the walk over: a FAIL met the call, the cap is reached, the call's
	/// clock stopped the universe, or the full-table flag stands? No result
	/// of a stopped walk is read.
	static bool stopped() {
		return call_failed() || engine::node_cap_reached
			|| engine::stopped_by_hook || bdd_node_table_exhausted;
	}

	/// The width the type @p t is read at: 0 for one the sweep does not
	/// read — untyped, not finite, or of another algebra than the query's.
	size_t width_of(ba_type_id t) {
		return types.admits(t) ? pack_modular_width<node>(t) : 0;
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

	/// The library variable of bit `i` of the bound variable ranked `k`.
	uint_t id(size_t k, size_t i) const {
		return static_cast<uint_t>(e.first[k] + i * e.step[k]);
	}

	/// The library variable of bit `i` of the bound variable `v`. A
	/// variable the enumeration did not rank is free, which the contract
	/// excludes: a FAIL, with variable 1 standing in for a result nothing
	/// reads.
	uint_t id(tref v, size_t i) const {
		const auto it = e.rank.find(v);
		if (it == e.rank.end()) {
			fail<node>();
			return 1;
		}
		return id(it->second, i);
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

	/// The bits of @p vars below their widths, variable by variable; a
	/// variable of a type the sweep does not read, or a free one, is FAIL.
	std::vector<uint_t> bits_of(const block& vars) {
		std::vector<uint_t> bits;
		for (tref v : vars) {
			const auto it = e.rank.find(v);
			if (width_of(tau::get(v).get_ba_type()) == 0
				|| it == e.rank.end())
				return fail<node>(), std::vector<uint_t>{};
			for (size_t i = 0; i < e.width[it->second]; ++i)
				bits.push_back(id(it->second, i));
		}
		return bits;
	}

	/// The BDDs of the members of the junction @p n.
	std::vector<sweep_bdd> member_bdds(tref n) {
		std::vector<sweep_bdd> bs;
		for (tref m : members<node>(n)) bs.push_back(formula(m));
		return bs;
	}

	static sweep_bdd conjunction(const std::vector<sweep_bdd>& bs);
	static sweep_bdd disjunction(const std::vector<sweep_bdd>& bs);
	static sweep_bdd relational_product(std::vector<sweep_bdd> bs,
		std::vector<uint_t> bits, bool closed);
	static sweep_bdd scheduled_product(const std::vector<sweep_bdd>& bs,
		const std::vector<uint_t>& bits);
	sweep_bdd quantified(tref body, std::vector<uint_t> bits,
		bool universal);
	sweep_bdd formula(tref n);
	const slices& term(tref n, reading& r);
};

/// `⋀ bs`: n-ary past `pairwise_and_max` members, else folded pairwise.
template <NodeType node>
sweep_bdd sweeper<node>::conjunction(const std::vector<sweep_bdd>& bs) {
	// A pairwise fold over a long chain can build intermediate
	// conjunctions far larger than the result, which the n-ary
	// conjunction never builds.
	if (bs.size() > pairwise_and_max) return handle::and_many(bs);
	sweep_bdd r;
	for (const sweep_bdd& b : bs) r = !r ? b : r & b;
	return r ? r : handle::one();
}

template <NodeType node>
sweep_bdd sweeper<node>::disjunction(const std::vector<sweep_bdd>& bs) {
	sweep_bdd r;
	for (const sweep_bdd& b : bs) r = !r ? b : r | b;
	return r ? r : handle::zero();
}

/// The first node budget of a closed relational product.
inline constexpr size_t product_budget_min = size_t(1) << 12;

/// Temporary bits have no names. Compare the interned handles by the
/// engine's references for this key alone. The key dies before reset.
struct product_member {
	const handle* h;
	bool operator==(const product_member& x) const { return *h == *x.h; }
	auto operator<=>(const product_member& x) const { return *h <=> *x.h; }
};

inline std::map<std::pair<std::vector<product_member>, std::vector<uint_t>>,
	sweep_bdd> relational_products;
/// The sorted support of every member a product has scheduled.
inline std::unordered_map<sweep_bdd, std::vector<uint_t>> member_supports;

/// `∃bits ⋀ bs`, read from `relational_products`, scheduled, or, when
/// @p closed, every member's support within `bits`, raced.
template <NodeType node>
sweep_bdd sweeper<node>::relational_product(std::vector<sweep_bdd> bs,
	std::vector<uint_t> bits, bool closed)
{
	std::ranges::sort(bits);
	// The schedule breaks ties by the members' order, so the key takes a
	// sorted copy.
	std::vector<product_member> sorted;
	sorted.reserve(bs.size());
	for (const auto& b : bs) sorted.push_back({ b.get() });
	std::ranges::sort(sorted);
	auto key = std::pair{ std::move(sorted), bits };
	if (const auto it = relational_products.find(key);
		it != relational_products.end()) return it->second;
	sweep_bdd r;
	if (!closed) r = scheduled_product(bs, bits);
	// A tightly constrained conjunction is small whole and large in
	// projections, a loose one the other way round.
	else for (size_t budget = product_budget_min, attempt = 0;; ++attempt) {
		const bool whole = attempt % 2 == 0;
		const size_t cap = engine::node_cap;
		engine::node_cap = std::min(cap, engine::V.size() + budget);
		r = !whole ? scheduled_product(bs, bits)
			: conjunction(bs)->is_zero() ? handle::zero() : handle::one();
		engine::node_cap = cap;
		// Past the sweep's own budget, or on a stop, the flags stay up; a
		// cut attempt leaves exact memos, so the next one resumes where it
		// stopped.
		if (engine::stopped_by_hook || !engine::node_cap_reached
			|| engine::V.size() >= cap) break;
		engine::node_cap_reached = false;
		if (!whole) budget *= 2;
	}
	if (!stopped()) relational_products.emplace(std::move(key), r);
	return r;
}

/// `∃bits ⋀ bs` by the file comment's schedule, `bits` sorted.
template <NodeType node>
sweep_bdd sweeper<node>::scheduled_product(const std::vector<sweep_bdd>& bs,
	const std::vector<uint_t>& bits)
{
	// Two members need no schedule: one product quantifies every bit.
	if (bs.size() == 2) return bs[0]->and_exists(bs[1], bits);
	// Per member, the positions in the sorted `bits` of the bits it holds.
	std::vector<std::vector<size_t>> held(bs.size());
	for (size_t m = 0; m < bs.size(); ++m) {
		const auto [it, fresh] = member_supports.try_emplace(bs[m]);
		if (fresh) for (const int_t v : bs[m]->get_vars())
			it->second.push_back(static_cast<uint_t>(v));
		auto b = bits.begin();
		for (const uint_t v : it->second) {
			b = std::lower_bound(b, bits.end(), v);
			if (b == bits.end()) break;
			if (*b == v) held[m].push_back(
				static_cast<size_t>(b - bits.begin()));
		}
	}
	// The components, by union-find over the members holding each bit.
	index_groups joined(bs.size());
	std::vector<size_t> holder(bits.size(), bs.size());
	for (size_t m = 0; m < bs.size(); ++m)
		for (const size_t b : held[m])
			if (holder[b] == bs.size()) holder[b] = m;
			else joined.join(m, holder[b]);
	// A member holding no bit of `bits` stands beside the products.
	std::vector<sweep_bdd> parts;
	std::vector<std::vector<size_t>> comps;
	std::vector<size_t> comp_of(bs.size(), bs.size());
	for (size_t m = 0; m < bs.size(); ++m) {
		if (held[m].empty()) {
			parts.push_back(bs[m]);
			continue;
		}
		size_t& c = comp_of[joined.root(m)];
		if (c == bs.size()) c = comps.size(), comps.emplace_back();
		comps[c].push_back(m);
	}
	// Per bit, the members not yet conjoined that hold it; open: a bit the
	// product holds and some member left holds too.
	std::vector<size_t> pending(bits.size(), 0);
	std::vector<bool> open(bits.size(), false);
	for (std::vector<size_t>& left : comps) {
		for (const size_t m : left) for (const size_t b : held[m]) ++pending[b];
		sweep_bdd acc = handle::one();
		while (!left.empty()) {
			size_t next = 0;
			std::pair<int, int> best{ 0, 0 };
			for (size_t i = 0; i < left.size(); ++i) {
				int grows = 0, retires = 0;
				for (const size_t b : held[left[i]])
					if (pending[b] == 1) ++retires, grows -= open[b];
					else grows += !open[b];
				const std::pair<int, int> key{ grows, -retires };
				if (i == 0 || key < best) best = key, next = i;
			}
			const size_t m = left[next];
			left.erase(left.begin() + static_cast<std::ptrdiff_t>(next));
			std::vector<uint_t> retired;
			for (const size_t b : held[m]) {
				if (--pending[b] == 0) retired.push_back(bits[b]);
				open[b] = pending[b] > 0;
			}
			// A step that quantifies nothing is a plain ∧, whose memo
			// serves every shifted copy of the pair.
			acc = retired.empty() ? acc & bs[m]
				: acc->and_exists(bs[m], std::move(retired));
			if (stopped() || acc->is_zero()) return acc;
		}
		parts.push_back(acc);
	}
	return conjunction(parts);
}

/// The run over @p bits, `∀` when @p universal, around @p body: over a
/// junction as the file comment says, elsewhere one pass over the body.
template <NodeType node>
sweep_bdd sweeper<node>::quantified(tref body, std::vector<uint_t> bits,
	bool universal)
{
	const bool conj = is_child<node>(body, tau::wff_and);
	if (!conj && !is_child<node>(body, tau::wff_or))
		return formula(body)->quantify(std::move(bits), universal);
	std::vector<sweep_bdd> bs = member_bdds(body);
	if (stopped()) return handle::hfalse;
	if (conj == universal) {
		// A member's quantify skips the bits it does not hold.
		for (sweep_bdd& b : bs) b = b->quantify(bits, universal);
		return conj ? conjunction(bs) : disjunction(bs);
	}
	if (conj) return relational_product(bs, bits, false);
	for (sweep_bdd& b : bs) b = ~b;
	return ~relational_product(bs, bits, false);
}

template <NodeType node>
sweep_bdd sweeper<node>::formula(tref n) {
	if (stopped()) return handle::hfalse;
	if (auto it = formulas.find(n); it != formulas.end()) return it->second;
	const tau& t = tau::get(n);
	sweep_bdd r;
	if (t.equals_T()) r = handle::one();
	else if (t.equals_F()) r = handle::zero();
	else if (t.child_is(tau::wff_neg)) r = ~formula(t[0].first());
	else if (t.child_is(tau::wff_and)) r = conjunction(member_bdds(n));
	else if (t.child_is(tau::wff_or)) r = disjunction(member_bdds(n));
	else if (is_child_quantifier<node>(n)) {
		const auto kind = binder_kind<node>(n);
		block run;
		tref body = n;
		while (is_child_quantifier<node>(body)
			&& binder_kind<node>(body) == kind)
		{
			run.push_back(binder_var<node>(body));
			body = binder_body<node>(body);
		}
		std::vector<uint_t> bits = bits_of(run);
		if (stopped()) return handle::hfalse;
		r = quantified(body, std::move(bits),
			kind == tau_term_bdd<node>::all);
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
		r = less(t[0].first(), t[0].second(), *a);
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
		const auto it = e.rank.find(t.first());
		if (it == e.rank.end()) return fail_term(r);
		// The whole vector, F at and above the width: the conversion reads
		// its operands at equal lengths.
		for (size_t i = 0; i < width; ++i)
			s[i] = i < e.width[it->second] ? handle::get(engine::add(
				id(it->second, i), engine::T, engine::F))
				: handle::zero();
	} else if (a.is(tau::bf_t) || a.is(tau::bf_f)) {
		s.assign(width, a.is(tau::bf_t) ? handle::one() : handle::zero());
	} else if (a.is_ba_constant()) {
		const auto bits = pack_modular_bits<node>(r.type, n);
		if (!bits) return fail_term(r);
		for (size_t i = 0; i < width; ++i)
			s[i] = (*bits)[width - 1 - i] == '1' ? handle::one()
				: handle::zero();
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

/// A sweep's verdict on its key and, for an OPEN sweep, on the key's DUAL:
/// the key with its open run flipped. `dual_truth` is read only for an open
/// sweep.
struct swept {
	bool truth;
	bool dual_truth;
};

/// The sweep over the canonical key `k`, or nothing when its bits need more
/// ids than the universe has, it outgrew its budget (`ctx.qbf_node_max`,
/// `ctx.qbf_open_node_max` when open), a FAIL stopped it, or the full-table
/// flag stood. An OPEN sweep, `open > 0`, takes the first `open` binders of
/// `k`, all of one kind, as the run and leaves their bits free: the body
/// under them is ONE BDD `B`, whatever its shape, read as `B = 1` and
/// `B ≠ 0` (§7 DECIDE_FINITE_OPEN). With @p t, the solver takes its turns
/// between the sweep's slices; a verdict stops the sweep.
template <NodeType node>
std::optional<swept> sweep(tref k, const ctx<node>& c, size_t open = 0,
	turns<node>* t = nullptr)
{
	using tau = tree<node>;
	// While the full-table flag stands every memoised operation answers F,
	// so no sweep could be read; a unit-of-work boundary lowers it, never a
	// sweep.
	if (bdd_node_table_exhausted) return std::nullopt;
	const enumeration<node> e = enumerate<node>(k, open);
	// The library checks an id against the shift width in Debug alone.
	if (e.bits >= size_t(1) << sweep_options.shiftW)
		return std::nullopt;
	// Only insertions spend nodes. No handle or operation memo from a
	// previous sweep may spare this one an insertion.
	relational_products.clear();
	member_supports = decltype(member_supports)();
	bdd_reset<Bool, sweep_options>();
	sweeper<node> s(e);
	using tbdd = tau_term_bdd<node>;
	auto is_all = [](tref q) { return binder_kind<node>(q) == tbdd::all; };
	const bool universal = is_child_quantifier<node>(k) && is_all(k);
	block run;
	tref body = k;
	while (is_child_quantifier<node>(body) && is_all(body) == universal
		&& (open == 0 || run.size() < open))
	{
		run.push_back(tau::trim_right_sibling(binder_var<node>(body)));
		body = tau::trim_right_sibling(binder_body<node>(body));
	}
	DBG(assert(open == 0 || run.size() == open);)
	const std::vector<uint_t> bits = s.bits_of(run);
	if (call_failed()) return std::nullopt;
	const size_t budget = open ? c.qbf_open_node_max : c.qbf_node_max;
	const cap_and_clock_scope<node> cap(engine::V.size()
		+ std::min(budget, SIZE_MAX - engine::V.size()), t);
	// The run needs no abstraction of its own: under ∀ it holds iff the
	// body is 1, under ∃ unless the body is 0.
	const bool conj = is_child<node>(body, tau::wff_and);
	if (open || run.empty() || (!conj && !is_child<node>(body, tau::wff_or)))
	{
		const sweep_bdd r = s.formula(body);
		if (s.stopped()) return std::nullopt;
		const bool all_reading = r->is_one(), ex_reading = !r->is_zero();
		return swept{ universal ? all_reading : ex_reading,
			universal ? ex_reading : all_reading };
	}
	// Over a closed junction, ∀ over ⋀ and ∃ over ⋁ read the members alone,
	// and the other kind the relational product, which a junction of its
	// units (1 for ⋀, 0 for ⋁) decides without one.
	std::vector<sweep_bdd> bs = s.member_bdds(body);
	if (s.stopped()) return std::nullopt;
	const bool units = std::ranges::all_of(bs, [conj](const sweep_bdd& b) {
		return conj ? b->is_one() : b->is_zero(); });
	bool truth = conj;
	if (conj == universal) truth = conj == units;
	else if (!units) {
		if (!conj) for (sweep_bdd& b : bs) b = ~b;
		const sweep_bdd r = s.relational_product(bs, bits, true);
		if (s.stopped()) return std::nullopt;
		truth = conj != r->is_zero();
	}
	return swept{ truth, truth };
}

} // namespace blast_detail

template <NodeType node>
std::optional<bool> decide_finite(tref k, ctx<node>& c) {
	using namespace blast_detail;
	if (const auto r = lookup<node, table::qbf_memo>(k)) return r;
	const auto prior = lookup<node, table::solver_memo>({ k, closed_decision::linear });
	if (prior && *prior != answer::unknown) return *prior == answer::sat;
	// A CHECK POINT (§3): past the limit, or after a FAIL, nothing is swept,
	// asked or recorded.
	if (call_should_stop<node>()) return std::nullopt;
	turns<node> t{ k, !prior };
	if (t.take_turns()) {
		t.take();
		if (t.verdict) return t.verdict;
		if (time_limit_expired()) return std::nullopt;
	}
	const auto r = sweep<node>(k, c, 0, t.take_turns() ? &t : nullptr);
	if (t.verdict) return t.verdict;
	if (r) {
		store<node, table::qbf_memo>(k, r->truth);
		return r->truth;
	}
	// A FAIL aborts the call, and a check point that stopped it ends the
	// decision: no budget miss for ASK to make up (§7).
	if (call_failed() || time_limit_expired()) return std::nullopt;
	// The sweep gave up: the solver, still in play, decides alone.
	if (t.in_play) {
		if (const answer a = ask<node>(k, closed_decision::linear);
			a != answer::unknown)
			return a == answer::sat;
	}
	// Both gave up: one taint source (§1 cache scope).
	if (!t.cut_off.empty()) note_cut_off(t.cut_off);
	taint<node>();
	return std::nullopt;
}

template <NodeType node>
closing decide_finite_open(tref all, tref ex, ctx<node>& c) {
	using tau = tree<node>;
	using namespace blast_detail;
	const auto key = std::pair{ all, ex };
	if (const auto* hit = find<node, table::projection_memo>(key);
		hit && hit->nodes <= c.qbf_open_node_max) return hit->result;
	// A CHECK POINT (§3), as before `decide_finite`'s sweep.
	if (call_should_stop<node>()) return closing::unknown;
	// The open run: the leading binders whose kind `ex` flips.
	size_t open = 0;
	for (tref m = all, n = ex; is_child_quantifier<node>(m)
		&& binder_kind<node>(m) != binder_kind<node>(n); ++open)
	{
		m = tau::trim_right_sibling(binder_body<node>(m));
		n = tau::trim_right_sibling(binder_body<node>(n));
	}
	if (const auto r = sweep<node>(all, c, open)) {
		const closing result = r->truth ? closing::valid
			: !r->dual_truth ? closing::unsat : closing::neither;
		// Entry zero is the seed shared by the two leaves.
		store<node, table::projection_memo>(key, {engine::V.size() - 1, result});
		return result;
	}
	// A FAIL aborts the call and taints already.
	if (call_failed()) return closing::unknown;
	// No ASK: the enclosing block that closes the re-wrap decides it; at
	// the top level `decide_leftovers` closes it once more. One stopped
	// sweep, one taint source, for both closings (§1).
	taint<node>();
	return closing::unknown;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__BLAST_TMPL_H__
