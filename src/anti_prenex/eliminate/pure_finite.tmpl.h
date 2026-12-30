// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file pure_finite.tmpl.h
 * @brief Template implementations for pure_finite.h. pure_finite.h says
 * what the method means; the comments here say how it is built.
 *
 * The freeze, the squeeze and the three conditions come from conditions.h,
 * the leaf-hazard test from atomless.h, the purity tests from terms.h, the
 * parts from parts.h, the decisions from `decide_finite` and
 * `decide_finite_open` (blast.h) and the fold of `FINITE_QUERY`'s re-wraps
 * from `fold_small_units` (driver/driver.h). What is written here is the
 * spec's step order, the subsumption scan, the query closing and the
 * per-part loop of tier 2.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__PURE_FINITE_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__PURE_FINITE_TMPL_H__
#include "pure_finite.h"

#include <algorithm>
#include <type_traits>
#include <utility>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

namespace pure_finite_detail {

/**
 * @brief §7 the MIDDLE TIER on the one negative `t`, a nested tree: the
 * ∨-join of its root's literal conditions and, unless they decide it, the
 * tier-2 answer of the clause with the rest of the root in `t`'s place.
 * `nullptr` when the root holds no literal member.
 *
 * Exact: `∃X(f = 0 ∧ (⋁L ∨ ⋁T′)) = ⋁_L ∃X(f = 0 ∧ ℓ) ∨ ∃X(f = 0 ∧ ⋁T′)`,
 * and the second disjunct implies `pos`.
 */
template <NodeType node>
tref middle_tier(tref t, const trefs& conjuncts, const block& X,
	const std::vector<component<node>>& comps, ctx<node>& c)
{
	trefs L, rest;
	for (tref m : members<node>(t))
		(is_literal<node>(m) ? L : rest).push_back(m);
	if (L.empty()) return nullptr;
	join_builder<node, false> r;
	for (tref l : L)
		if (r.insert(negative_condition<node>(
			term_of<node>(l, regime::backed), comps, X, c)))
			return r.result();
	trefs clause = conjuncts;
	*std::ranges::find(clause, t) = simplified_or_join<node>(rest);
	r.insert(finite_tier2<node>(clause, X, c));
	return r.result();
}

} // namespace pure_finite_detail

// --- opaque? ----------------------------------------------------------------------

template <NodeType node>
bool pure_finite_opaque(tref conjunct, const block& X,
	std::optional<size_t> owner)
{
	using tau = tree<node>;
	// Swallowed whole into the tier-2 query, where the sweep reads it. The
	// guard keeps its types to one finite algebra, so one type names it.
	if (is_linear_arithmetic<node>(conjunct))
		return !finite_types<node>(owner).admits(
			find_ba_type<node>(conjunct));
	auto literal_opaque = [&X](tref l) {
		return !is_pure_equation<node>(l, &X)
			|| atomless_opaque<node>(l, X);
	};
	if (is_child<node>(atom_of<node>(conjunct), tau::bf_eq))
		return literal_opaque(conjunct);
	if (is_negative_tree<node>(conjunct)) {
		// LITERAL-WISE: one walk down to the negated equations, each
		// once, stopping at the first opaque one and never entering a
		// term.
		bool opaque = false;
		auto check = [&opaque, &literal_opaque](tref m) {
			if (!is_negated_equation<node>(m) || !literal_opaque(m))
				return true;
			return opaque = true, false;
		};
		auto up = [](tref) {};
		pre_order<node>(conjunct).search_unique(check,
			while_is_formula<node>, up);
		return opaque;
	}
	// Swallowed whole into the tier-2 query when the sweep can read it.
	if (is_child_quantifier<node>(conjunct)) {
		type_set types;
		if (!is_pure_formula<node>(conjunct, &types)) return true;
		finite_types<node> readable(owner);
		return !std::ranges::all_of(types, [&readable](ba_type_id t) {
			return readable.admits(t); });
	}
	return true;
}

// --- SUBSUME_NEGATIVES ------------------------------------------------------------

namespace pure_finite_detail {

/// A negative's term as `SUBSUME_NEGATIVES` tests it: its BDD `g`, its
/// value type, and the union `f` of its type's positives.
template <NodeType node>
struct subsumed_term {
	using ref = typename tau_term_bdd<node>::ref;
	ref g;
	ba_type_id type;
	ref f;
};

/// Each width has its own equation, the empty union when none was given.
template <NodeType node>
subsumed_term<node> term_of_literal(tref l, const trefs& f) {
	using tbdd = tau_term_bdd<node>;
	const tref g = term_of<node>(l, regime::backed);
	const auto type = find_ba_type<node>(g);
	const auto it = std::ranges::find_if(f, [type](tref t) {
		return find_ba_type<node>(t) == type; });
	return { terms_detail::bdd_of<node>(g), type,
		it == f.end() ? tbdd::F : terms_detail::bdd_of<node>(*it) };
}

/**
 * @brief `SUBSUME_NEGATIVES`' scan, its three rules in the spec's order.
 * `lits[i]` holds the literals conjunct `i` brings — itself for a single,
 * the members of a flat tree, none otherwise — and `out[i]` the conjunct as
 * it ends up: `nullptr` once dropped, a pruned tree rebuilt.
 *
 * Each rule tests against survivors alone, so every chain of drops ends at
 * a negative that stays: no two negatives drop each other.
 */
template <NodeType node>
void subsume_scan(const trefs& f, std::vector<trefs>& lits, trefs& out) {
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	using term = subsumed_term<node>;
	using terms_t = std::vector<term>;
	// `f′·gᵢ·gⱼ′` is derived, so its node test's sweep is dropped.
	auto below = [](const term& gi, const term& gj) {
		if (gi.type != gj.type) return false;
		const auto t = tbdd::bdd_and(tbdd::bdd_and(tbdd::bdd_not(gi.f), gi.g),
			tbdd::bdd_not(gj.g));
		return node_test<node>(thandle::convert_to_tau_node_or_term(
			thandle(t), gi.type), node_question::zero)
			.is(node_question::zero);
	};
	// Some `g ∈ gs` with `g ⊑ h`, and some with `h ⊑ g`.
	auto some_below = [&below](const terms_t& gs, const term& h) {
		return std::ranges::any_of(gs, [&](const term& g) {
			return below(g, h); });
	};
	auto some_above = [&below](const terms_t& gs, const term& h) {
		return std::ranges::any_of(gs, [&](const term& g) {
			return below(h, g); });
	};
	// Each literal's BDD, built once for every test it takes part in.
	std::vector<terms_t> terms(lits.size());
	for (size_t i = 0; i < lits.size(); ++i)
		for (tref l : lits[i])
			terms[i].push_back(term_of_literal<node>(l, f));
	// Inside a flat tree, a disjunction, the smaller member goes.
	std::vector<size_t> trees;
	for (size_t i = 0; i < lits.size(); ++i) {
		if (lits[i].size() < 2) continue;
		trefs kl;
		terms_t kt;
		for (size_t m = 0; m < lits[i].size(); ++m) {
			if (some_above(kt, terms[i][m])) continue;
			kl.push_back(lits[i][m]);
			kt.push_back(terms[i][m]);
		}
		if (kl.size() < lits[i].size()) {
			out[i] = simplified_or_join<node>(kl);
			lits[i] = std::move(kl);
			terms[i] = std::move(kt);
		}
		if (lits[i].size() >= 2) trees.push_back(i);
	}
	// In the conjunction of singles the larger goes.
	std::vector<size_t> keep;
	terms_t kept;
	for (size_t j = 0; j < lits.size(); ++j) {
		if (lits[j].size() != 1) continue;
		if (some_below(kept, terms[j][0])) {
			out[j] = nullptr;
			continue;
		}
		keep.push_back(j);
		kept.push_back(terms[j][0]);
	}
	// Across, each rule against what survived the one before: a tree a
	// single implies, a single a tree implies, a tree another kept tree
	// implies.
	for (size_t t : trees)
		if (std::ranges::any_of(terms[t], [&](const term& m) {
			return some_below(kept, m); })) out[t] = nullptr;
	for (size_t k : keep)
		if (std::ranges::any_of(trees, [&](size_t t) {
			return out[t] && std::ranges::all_of(terms[t],
				[&](const term& m) { return below(m, terms[k][0]); });
		})) out[k] = nullptr;
	std::vector<size_t> kept_trees;
	for (size_t t : trees) {
		if (!out[t]) continue;
		if (std::ranges::any_of(kept_trees, [&](size_t s) {
			return std::ranges::all_of(terms[s], [&](const term& m) {
				return some_above(terms[t], m); });
		})) out[t] = nullptr;
		else kept_trees.push_back(t);
	}
}

} // namespace pure_finite_detail

template <NodeType node>
subsume_result<node> subsume_negatives(const trefs& f, const trefs& conjuncts,
	const block& X, ctx<node>& c)
{
	using tau = tree<node>;
	// A LINEAR conjunct is neither a positive nor a negative (§1).
	auto negative = [&X](tref m) {
		return (is_negated_equation<node>(m)
				|| is_negative_tree<node>(m))
			&& !is_accepted_linear<node>(m, X);
	};
	std::vector<trefs> lits(conjuncts.size());
	size_t count = 0, negatives = 0;
	for (size_t i = 0; i < conjuncts.size(); ++i) {
		if (!negative(conjuncts[i])) continue;
		++negatives;
		if (is_negated_equation<node>(conjuncts[i]))
			lits[i] = { conjuncts[i] };
		else if (is_flat_tree<node>(conjuncts[i]))
			lits[i] = members<node>(conjuncts[i]);
		count += lits[i].size();
	}
	// A flat tree is a disjunction, so one guaranteed member retires it.
	// A lone negative already has its projection, with no competition.
	trefs out = conjuncts;
	if (negatives > 1 && !f.empty()) {
		auto met = [&f](tref l) {
			const auto t = pure_finite_detail::term_of_literal<node>(l, f);
			return t.f != tau_term_bdd<node>::F && already_met<node>(t.f, t.g, t.type);
		};
		for (size_t i = 0; i < lits.size(); ++i) {
			if (!std::ranges::any_of(lits[i], met)) continue;
			count -= lits[i].size();
			out[i] = nullptr;
			lits[i].clear();
		}
	}
	if (count > 1 && count <= c.subsume_max)
		pure_finite_detail::subsume_scan<node>(f, lits, out);
	// Gated or not, `X` keeps what still occurs, in its own order.
	subsume_result<node> r;
	subtree_unordered_set<node> held;
	for (tref m : out) {
		if (!m) continue;
		r.conjuncts.push_back(m);
		if (negative(m)) r.negatives.push_back(m);
		for (tref x : fv_intersect<node>(m, X)) held.insert(x);
	}
	for (tref x : X)
		if (held.contains(x)) r.X.push_back(tau::trim_right_sibling(x));
	return r;
}

// --- the closing ------------------------------------------------------------------

template <NodeType node, typename Decide, typename Close, typename Fold>
tref query_or_rewrap(const trefs& conjuncts, const block& X, Decide&& decide,
	Close&& close, Fold&& fold)
{
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	// The re-wrap goes over the PREPARED clause; the finished form exists
	// for the query alone.
	const tref phi = simplified_and_join<node>(conjuncts);
	// A fold can drop a block variable's last use, so its re-wrap narrows.
	// Where a binder would stay, the methods for a whole system are asked;
	// a condition that counts is left to COUNT_COMPETING, at the outermost
	// binders alone.
	auto undecided = [&] {
		tref f = phi;
		block left = X;
		if constexpr (!std::is_same_v<std::remove_cvref_t<Fold>,
			std::identity>)
		{
			f = fold(phi);
			left = fv_intersect<node>(f, X);
		}
		if (!left.empty()) {
			const trefs clause = is_child<node>(f, tau::wff_and)
				? members<node>(f) : trefs{ f };
			auto s = solve_horn<node>(clause, left);
			if (!s) s = solve_horn<node>(clause, left, true);
			if (!s) s = solve_two_literals<node>(clause, left);
			if (s && !s->counted) return s->condition;
		}
		return rewrap<node>(f, left);
	};
	const tref q = fuse_constants<node>(
		term_handle<node>::convert_to_tau_terms(rewrap<node>(phi, X)));
	if (tau::get(q).equals_T() || tau::get(q).equals_F()) return q;
	// A call is a coefficient for projection only. Neither closing can
	// bind its function as a word or read the call in the bit sweep.
	if (tau::get(q).find_top(is<node, tau::bf_ref>)) return undecided();
	const trefs Z = get_free_vars<node>(q);
	if (Z.empty()) {
		if (const std::optional<bool> r =
			decide(canonicalise_binder_ids<node>(q)))
			return *r ? _T<node>() : _F<node>();
		return undecided();
	}
	// A capture is no variable: a binder over it would be malformed.
	if (!std::ranges::all_of(Z,
		[](tref z) { return tau::get(z).is(tau::variable); }))
		return undecided();
	// Open: valid under `∀Z`, or unsatisfiable under `∃Z`; detection only.
	const tref k = canonicalise_binder_ids<node>(
		rewrap<node>(q, Z, tbdd::all));
	// Ids depend on depth alone, so the `∃Z` key is the `∀Z` one with its
	// closing binders flipped.
	block Zk;
	tref body = k;
	for (size_t i = 0; i < Z.size(); ++i) {
		Zk.push_back(tau::trim_right_sibling(binder_var<node>(body)));
		body = tau::trim_right_sibling(binder_body<node>(body));
	}
	const closing r = close(k, rewrap<node>(body, Zk, tbdd::ex));
	if (r == closing::valid) return _T<node>();
	if (r == closing::unsat) return _F<node>();
	return undecided();
}

// --- FINITE_TIER2 -----------------------------------------------------------------

template <NodeType node>
tref finite_tier2(const trefs& conjuncts, const block& X, ctx<node>& c) {
	using tau = tree<node>;
	const std::vector<part<node>> ps = parts<node>(conjuncts, X);
	// Smallest first by `Σ|conjunct|`, ties in the parts' order.
	std::vector<std::pair<size_t, size_t>> by_size;
	for (size_t i = 0; i < ps.size(); ++i) {
		if (std::ranges::all_of(ps[i].conjuncts, [&X](tref m) {
			return is_child<node>(m, tau::bf_eq)
				&& !is_accepted_linear<node>(m, X); })) continue;
		size_t size = 0;
		for (tref m : ps[i].conjuncts) size += formula_size<node>(m);
		by_size.emplace_back(size, i);
	}
	std::ranges::sort(by_size);
	auto decide = [&c](tref q) { return decide_finite<node>(q, c); };
	auto close = [&c](tref all, tref ex) {
		return decide_finite_open<node>(all, ex, c); };
	auto fold = [&c](tref p) { return fold_small_units<node>(p, c); };
	join_builder<node, true> acc;
	for (const auto& sized : by_size) {
		// §7 FINITE_QUERY on the part.
		const part<node>& p = ps[sized.second];
		if (acc.insert(query_or_rewrap<node>(p.conjuncts, p.vars, decide,
			close, fold))) return _F<node>();
	}
	return acc.result();
}

// --- ELIMINATE_PURE_FINITE_CLAUSE -------------------------------------------------

template <NodeType node>
tref eliminate_pure_finite_clause(const trefs& conjuncts, const block& X,
	ctx<node>& c)
{
	using tau = tree<node>;
	// 1. FREEZE, by connected component: what is left is pure and
	// readable, through its terms or as a query. Every type of the block
	// has one owner, `METHOD`'s finite row.
	const std::optional<size_t> owner = pack_owner_index<node>(
		tau::get(X.front()).get_ba_type());
	auto method = [&c](const trefs& A, const block& Xp) {
		return eliminate_pure_finite_clause<node>(A, Xp, c); };
	const freeze_result<node> fr = freeze_opaque_components<node>(method,
		conjuncts,
		X, [&X, owner](tref m) {
			return pure_finite_opaque<node>(m, X, owner); });
	// Its visible part unsatisfiable, the clause is.
	if (fr.X.empty() || tau::get(fr.frozen).equals_F()) return fr.frozen;
	// 2. SQUEEZE, then SUBSUME modulo each type's `f`. The components
	// stand: a variable the subsumption drops sat in no positive.
	const squeeze_result<node> s = squeeze<node>(fr.conjuncts, fr.X, c);
	if (s.decided_false) return _F<node>();
	const subsume_result<node> sb = subsume_negatives<node>(s.f,
		s.conjuncts, fr.X, c);
	if (sb.X.empty())
		return simplified_and_join<node>(concat(trefs{ fr.frozen },
			sb.conjuncts));
	// 3. `pos`, implied by the clause: its `F` decides before any query.
	const tref pos = positive_condition<node>(s.comps, c);
	if (tau::get(pos).equals_F()) return _F<node>();
	// 3′. The parts the atomless rule answers on a finite type too, and the
	// tiers below on what is left (horn.h).
	if (const std::optional<tref> h = horn_parts<node>(sb.conjuncts, sb.X,
		s.comps, c))
			return simplified_and_join<node>(trefs{ fr.frozen, pos, *h });
	// 4. Parts with a single literal or flat tree went through HORN_PART.
	// Only a nested tree can still have a literal to project on its own.
	const bool swallowed = std::ranges::any_of(sb.conjuncts, [&sb](tref m) {
		return is_child_quantifier<node>(m)
			|| is_accepted_linear<node>(m, sb.X); });
	const trefs& negs = sb.negatives;
	if (!swallowed && negs.empty())
		return simplified_and_join<node>(trefs{ fr.frozen, pos });
	if (!swallowed && negs.size() == 1)
		if (const tref r = pure_finite_detail::middle_tier<node>(negs.front(),
			sb.conjuncts, sb.X, s.comps, c))
			return simplified_and_join<node>(
				trefs{ fr.frozen, pos, r });
	// 5. TIER 2; `pos` stands beside it for the parts it already decides.
	return simplified_and_join<node>(trefs{ fr.frozen, pos,
		finite_tier2<node>(sb.conjuncts, sb.X, c) });
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__PURE_FINITE_TMPL_H__
